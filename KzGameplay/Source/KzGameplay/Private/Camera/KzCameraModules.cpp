// Copyright 2026 kirzo

#include "Camera/KzCameraModules.h"
#include "Camera/KzCameraLimit.h"
#include "Camera/KzCameraRigComponent.h"
#include "Collision/KzGJK.h"
#include "Collision/KzHitResult.h"
#include "Components/KzShapeComponent.h"
#include "Components/KzSplineFollowerComponent.h"
#include "Components/SplineComponent.h"
#include "Core/KzRegistrySubsystem.h"
#include "DrawDebugHelpers.h"
#include "Engine/EngineTypes.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "KzDrawDebugHelpers.h"
#include "SceneView.h"
#include "Slate/SceneViewport.h"

namespace
{
	constexpr float DebugThickness = 1.5f;

	/** For lines leaving the camera: one pixel wide, so seen from that camera they are a dot and not a square filling the screen. */
	constexpr float DebugThicknessFromCamera = 0.0f;

	/** How close to a face of the dead zone's box the target counts as up against it. */
	constexpr double FaceTolerance = 1.0;

	/** How far outside a blocking shape the focus is left, so the next sweep starts clear of it. */
	constexpr double LimitSkin = 0.1;

	/** Slides along blocking shapes in a frame, and passes to push the focus out of overlapping ones. Two cover a corner. */
	constexpr int32 MaxLimitPasses = 3;

	/** How long a stick let go takes to spring back to the centre: the smaller pushes on the way don't shorten the lead kept. */
	constexpr float LeadReleaseTime = 0.15f;

	/** Half the view's width at a point's depth along it. */
	double GetHalfViewWidth(const FMinimalViewInfo& View, const FVector& Point)
	{
		const double Depth = FMath::Max(FVector::DotProduct(Point - View.Location, View.Rotation.Vector()), 1.0);
		return Depth * FMath::Tan(FMath::DegreesToRadians(View.FOV * 0.5));
	}

	struct FLimitShape
	{
		FKzShapeInstance Shape;
		FVector Location;
		FQuat Rotation;
		FBox Bounds;

		bool Contains(const FVector& Point) const { return Shape.IntersectsPoint(Location, Rotation, Point); }
	};

	/** Moves a point inside blocking shapes out through the nearest face, found by casting in along each axis of the shape. */
	FVector PushOut(FVector Point, TConstArrayView<FLimitShape> Blockers)
	{
		for (int32 Pass = 0; Pass < MaxLimitPasses; ++Pass)
		{
			bool bMoved = false;

			for (const FLimitShape& Blocker : Blockers)
			{
				if (!Blocker.Contains(Point)) continue;

				// From past the shape's bounds every cast starts outside it.
				const double Reach = Blocker.Bounds.GetSize().Size() + 1.0;
				double BestExit = TNumericLimits<double>::Max();
				FVector BestPoint = Point;

				for (int32 Side = 0; Side < 6; ++Side)
				{
					FVector Axis = FVector::ZeroVector;
					Axis[Side / 2] = Side % 2 ? -1.0 : 1.0;
					const FVector Out = Blocker.Rotation.RotateVector(Axis);

					FKzHitResult Hit;
					if (Kz::GJK::Raycast(Hit, Point + Out * Reach, -Out, static_cast<float>(Reach), Blocker.Shape, Blocker.Location, Blocker.Rotation) && Reach - Hit.Distance < BestExit)
					{
						BestExit = Reach - Hit.Distance;
						BestPoint = Hit.Location + Hit.Normal * LimitSkin;
					}
				}

				bMoved |= BestPoint != Point;
				Point = BestPoint;
			}

			if (!bMoved) break;
		}

		return Point;
	}

	/** Rotation of the follower's spline at the point the camera hangs from; without a spline, the reference's. */
	FQuat GetSplineRotation(const FKzCameraContext& Context)
	{
		const UKzSplineFollowerComponent* SplineFollower = Context.Follower;
		const USplineComponent* Spline = SplineFollower ? SplineFollower->GetSpline() : nullptr;
		if (!Spline) return Context.Reference.GetRotation();

		const float Distance = UKzSplineFollowerComponent::FindClosestDistance(Spline, Context.Reference.GetLocation(), 0, SplineFollower->GetCurrentDistance());
		return Spline->GetQuaternionAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World);
	}

	/** Rotation of a space's frame. Camera is the view as aimed from where the camera hangs, unset during the focus stages. */
	FQuat GetSpaceRotation(const FKzCameraContext& Context, EKzCameraSpace Space)
	{
		switch (Space)
		{
		case EKzCameraSpace::Reference: return Context.Reference.GetRotation();
		case EKzCameraSpace::Camera: return Context.View.Quaternion();
		case EKzCameraSpace::Spline: return GetSplineRotation(Context);
		case EKzCameraSpace::World: break;
		}
		return FQuat::Identity;
	}

	/** The direction an arm moves the camera along: its authored rotation taken in the space, the view itself in Camera, less the world axes left out. */
	FVector GetArmDirection(const FKzCameraContext& Context, EKzCameraSpace Space, int32 Axes)
	{
		FVector Direction = Space == EKzCameraSpace::Camera
			? Context.View.Vector()
			: (GetSpaceRotation(Context, Space) * Context.CameraRelative.GetRotation()).GetForwardVector();

		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (!(Axes & (1 << Axis)))
			{
				Direction[Axis] = 0.0;
			}
		}
		return Direction.GetSafeNormal();
	}

	/** How the screen places a point in view axes (X ahead, Y right, Z up): across at Y / X * Scale.X + Center.X, and up at Z / X * Scale.Y + Center.Y. */
	struct FScreenProjection
	{
		FVector2D Scale;
		FVector2D Center;
	};

	/** The first local player's projection as the engine renders it, with its aspect ratio and black bars. Without one, as in the editor, the last view's. */
	FScreenProjection GetScreenProjection(const FKzCameraContext& Context)
	{
		const UWorld* World = Context.Rig ? Context.Rig->GetWorld() : nullptr;
		const ULocalPlayer* LocalPlayer = World ? World->GetFirstLocalPlayerFromController() : nullptr;
		FSceneViewProjectionData Data;
		if (LocalPlayer && LocalPlayer->ViewportClient && LocalPlayer->ViewportClient->Viewport && LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Data))
		{
			const FMatrix& Matrix = Data.ProjectionMatrix;
			return { FVector2D(Matrix.M[0][0], Matrix.M[1][1]), FVector2D(Matrix.M[2][0], Matrix.M[2][1]) };
		}

		const FMinimalViewInfo& View = Context.LastView;
		const double Scale = 1.0 / FMath::Tan(FMath::DegreesToRadians(FMath::Max(View.FOV, 1.0f) * 0.5));
		return { FVector2D(Scale, Scale * FMath::Max(View.AspectRatio, 0.01f)), FVector2D::ZeroVector };
	}

	/**
	 * How far the camera has to move by Move per unit, both in view axes, for Point to fit inside Limit of the screen. Multiplied out by the
	 * point's depth, each side of the screen is linear in the move. Zero if it already fits, the largest double if moving can't fit it.
	 */
	double GetMoveToFit(const FVector& Point, const FVector& Move, const FScreenProjection& Projection, const FVector2D& Limit)
	{
		constexpr double MinDepth = 1.0;
		constexpr double Never = TNumericLimits<double>::Max();

		double Needed = 0.0;
		if (Point.X < MinDepth)
		{
			if (Move.X <= 0.0) return Never;
			Needed = (MinDepth - Point.X) / Move.X;
		}

		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const double Across = Point[Axis + 1];
			const double MoveAcross = Move[Axis + 1];
			for (const double Side : { 1.0, -1.0 })
			{
				// Side * (Across / Depth * Scale + Center) <= Limit, with Across and Depth growing by the move.
				const double Room = Limit[Axis] - Side * Projection.Center[Axis];
				const double Slope = Side * Projection.Scale[Axis] * MoveAcross - Room * Move.X;
				const double Spare = Room * Point.X - Side * Projection.Scale[Axis] * Across;
				if (Spare >= 0.0) continue;
				if (Slope >= 0.0) return Never;
				Needed = FMath::Max(Needed, Spare / Slope);
			}
		}
		return Needed;
	}

	/** Moves a point towards Goal, stopping at the blocking shapes in the way and sliding along them with what is left of the move. */
	FVector Sweep(FVector Point, FVector Goal, TConstArrayView<FLimitShape> Blockers)
	{
		for (int32 Pass = 0; Pass < MaxLimitPasses; ++Pass)
		{
			const FVector Move = Goal - Point;
			const double Length = Move.Size();
			if (Length < UE_KINDA_SMALL_NUMBER) return Goal;

			const FVector Direction = Move / Length;
			FKzHitResult Hit;
			bool bHit = false;

			for (const FLimitShape& Blocker : Blockers)
			{
				// A cast from inside would stop the point where it stands; the next frame pushes it out instead.
				if (Blocker.Contains(Point)) continue;

				FKzHitResult BlockerHit;
				if (Kz::GJK::Raycast(BlockerHit, Point, Direction, static_cast<float>(Length), Blocker.Shape, Blocker.Location, Blocker.Rotation) && (!bHit || BlockerHit.Distance < Hit.Distance))
				{
					Hit = BlockerHit;
					bHit = true;
				}
			}

			if (!bHit) return Goal;

			Point = Hit.Location + Hit.Normal * LimitSkin;
			Goal = Point + FVector::VectorPlaneProject(Goal - Point, Hit.Normal);
		}

		return Point;
	}
}

UKzCameraModule_DeadZone::UKzCameraModule_DeadZone()
{
	Stage = EKzCameraStage::Track;
	bHasState = true;
}

void UKzCameraModule_DeadZone::InheritState_Implementation(const UKzCameraModule* From)
{
	const ThisClass* Other = Cast<ThisClass>(From);
	if (!Other || !Other->bInitialized)
	{
		bInitialized = false;
		return;
	}

	Center = Other->Center;
	Velocity = Other->Velocity;
	Braking = Other->Braking;
	bInitialized = true;
}

FVector UKzCameraModule_DeadZone::GetHalfSize(const FKzCameraContext& Context, const FQuat& Axes) const
{
	const bool bLevel = Alignment == EKzCameraDeadZoneAlignment::Level;

	if (Units == EKzCameraDeadZoneUnits::Centimeters)
	{
		return bLevel ? FVector(Vertical, Horizontal, Height) : FVector(Depth, Horizontal, Vertical);
	}

	// Half the view, at the depth of the focus.
	const FMinimalViewInfo& View = Context.LastView;
	const double HalfWidth = GetHalfViewWidth(View, Center);
	const double HalfHeight = HalfWidth / FMath::Max(View.AspectRatio, 0.01f);

	if (!bLevel)
	{
		return FVector(0.0, HalfWidth * Horizontal, HalfHeight * Vertical);
	}

	// Each side reaches as far as the target goes along it before it leaves that much of the screen. Seen from above at some pitch, ground
	// along the view takes up only the sine of it in screen. Perspective would widen the far side a little, by the box's depth over the
	// focus's: a few percent for a box well inside the screen, so it stays a box.
	const FQuat ViewYaw = FRotator(0.0, View.Rotation.Yaw, 0.0).Quaternion();
	const double LookDown = FMath::Max(FMath::Sin(FMath::DegreesToRadians(-View.Rotation.Pitch)), 0.1);
	const auto Reach = [&](const FVector& Side)
	{
		const FVector OnView = ViewYaw.UnrotateVector(Side);
		const double Across = FMath::Abs(OnView.Y);
		const double Along = FMath::Abs(OnView.X) * LookDown;
		return FMath::Min(Across > UE_KINDA_SMALL_NUMBER ? HalfWidth * Horizontal / Across : TNumericLimits<double>::Max(), Along > UE_KINDA_SMALL_NUMBER ? HalfHeight * Vertical / Along : TNumericLimits<double>::Max());
	};

	return FVector(Reach(Axes.GetForwardVector()), Reach(Axes.GetRightVector()), Height);
}

FQuat UKzCameraModule_DeadZone::GetAxes(const FKzCameraContext& Context) const
{
	// The view as last seen, once aimed: the rest view can point far from it when a Look At turns the camera.
	const FRotator ViewRotation = Context.LastView.Rotation;
	if (Alignment == EKzCameraDeadZoneAlignment::View)
	{
		return ViewRotation.Quaternion();
	}

	double BaseYaw = 0.0;
	switch (Space)
	{
	case EKzCameraSpace::Reference:
		BaseYaw = Context.Reference.Rotator().Yaw;
		break;
	case EKzCameraSpace::Camera:
		BaseYaw = ViewRotation.Yaw;
		break;
	case EKzCameraSpace::World:
		break;
	case EKzCameraSpace::Spline:
		BaseYaw = GetSplineRotation(Context).Rotator().Yaw;
		break;
	}
	return FRotator(0.0, BaseYaw + Yaw, 0.0).Quaternion();
}

FKzCameraPose UKzCameraModule_DeadZone::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	const FQuat Axes = GetAxes(Context);
	HalfSize = GetHalfSize(Context, Axes);

	const float DeltaTime = Context.DeltaTime;

	if (!bInitialized || Context.bTeleport)
	{
		Center = Pose.Focus;
		Velocity = FVector::ZeroVector;
		Braking = 0.0f;
		bInitialized = true;
	}
	else
	{
		const FVector PreviousCenter = Center;

		// Released, the box slides on, braking evenly so it stops Inertia seconds after the push ended.
		const double Speed = Velocity.Size();
		if (Speed > 0.0)
		{
			const double NewSpeed = FMath::Max(Speed - Braking * DeltaTime, 0.0);
			Center += Velocity / Speed * ((Speed + NewSpeed) * 0.5 * DeltaTime);
			Velocity *= NewSpeed / Speed;
		}

		// Whatever of the target sticks out drags the zone: past a box's faces axis by axis, past a round edge along its line from the centre.
		// An axis without size follows the target.
		const FVector Offset = Axes.UnrotateVector(Pose.Focus - Center);
		const bool bRound = Shape == EKzCameraDeadZoneShape::Round;

		FVector Drag = FVector::ZeroVector;
		double RoundDistanceSquared = 0.0;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (HalfSize[Axis] <= UE_KINDA_SMALL_NUMBER)
			{
				Drag[Axis] = Offset[Axis];
			}
			else if (bRound)
			{
				RoundDistanceSquared += FMath::Square(Offset[Axis] / HalfSize[Axis]);
			}
			else if (FMath::Abs(Offset[Axis]) > HalfSize[Axis])
			{
				Drag[Axis] = FMath::Sign(Offset[Axis]) * (FMath::Abs(Offset[Axis]) - HalfSize[Axis]);
			}
		}

		if (RoundDistanceSquared > 1.0)
		{
			const double Outside = 1.0 - 1.0 / FMath::Sqrt(RoundDistanceSquared);
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				if (HalfSize[Axis] > UE_KINDA_SMALL_NUMBER)
				{
					Drag[Axis] = Offset[Axis] * Outside;
				}
			}
		}

		Center += Axes.RotateVector(Drag);

		// While pushed (or stopped by the target at its trailing edge), the box moves at the target's pace; that is the speed it brakes from.
		if (Inertia <= 0.0f)
		{
			Velocity = FVector::ZeroVector;
		}
		else if (!Drag.IsZero() && DeltaTime > UE_KINDA_SMALL_NUMBER)
		{
			Velocity = (Center - PreviousCenter) / DeltaTime;
			Braking = Velocity.Size() / Inertia;
		}
	}

	FKzCameraPose Result = Pose;
	Result.Focus = Center;
	Result.FocusSlack = HalfSize;
	Result.FocusSlackRotation = Axes.Rotator();
	Result.bFocusSlackRound = Shape == EKzCameraDeadZoneShape::Round;
	return Result;
}

void UKzCameraModule_DeadZone::DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const
{
	// The zone in effect, as the layers blend it: a dead zone set to nothing draws nothing.
	const FVector& Size = Out.FocusSlack;
	if (Size.IsNearlyZero()) return;

	const FVector& ZoneCenter = Out.Focus;
	const FQuat Axes = Out.FocusSlackRotation.Quaternion();
	if (!Out.bFocusSlackRound)
	{
		DrawDebugBox(GetWorld(), ZoneCenter, Size.ComponentMax(FVector(1.0)), Axes, FColor::Cyan, false, -1.0f, SDPG_Foreground, DebugThickness);
		return;
	}

	// An ellipse across each pair of axes with size: one for a flat zone, three for a solid one. With a single axis, a segment.
	const FVector Radii[3] = { Axes.GetAxisX() * Size.X, Axes.GetAxisY() * Size.Y, Axes.GetAxisZ() * Size.Z };
	int32 Sized = 0;
	for (int32 First = 0; First < 3; ++First)
	{
		if (Size[First] <= UE_KINDA_SMALL_NUMBER) continue;
		++Sized;

		for (int32 Second = First + 1; Second < 3; ++Second)
		{
			if (Size[Second] <= UE_KINDA_SMALL_NUMBER) continue;

			constexpr int32 Segments = 32;
			FVector Previous = ZoneCenter + Radii[First];
			for (int32 Segment = 1; Segment <= Segments; ++Segment)
			{
				const double Angle = UE_TWO_PI * Segment / Segments;
				const FVector Point = ZoneCenter + Radii[First] * FMath::Cos(Angle) + Radii[Second] * FMath::Sin(Angle);
				DrawDebugLine(GetWorld(), Previous, Point, FColor::Cyan, false, -1.0f, SDPG_Foreground, DebugThickness);
				Previous = Point;
			}
		}
	}

	if (Sized == 1)
	{
		const FVector Radius = Radii[0] + Radii[1] + Radii[2];
		DrawDebugLine(GetWorld(), ZoneCenter - Radius, ZoneCenter + Radius, FColor::Cyan, false, -1.0f, SDPG_Foreground, DebugThickness);
	}
}

UKzCameraModule_LookAhead::UKzCameraModule_LookAhead()
{
	Stage = EKzCameraStage::Lead;
	bHasState = true;
}

void UKzCameraModule_LookAhead::InheritState_Implementation(const UKzCameraModule* From)
{
	const ThisClass* Other = Cast<ThisClass>(From);
	if (!Other || !Other->bInitialized)
	{
		bInitialized = false;
		return;
	}

	IdleTime = Other->IdleTime;
	DesiredLead = Other->DesiredLead;
	PeakLead = Other->PeakLead;
	PeakAge = Other->PeakAge;
	Lead = Other->Lead;
	Rate = Other->Rate;
	bInitialized = true;
}

FKzCameraPose UKzCameraModule_LookAhead::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	// With several targets, where they head together. Digital, each one only says which way.
	const bool bDigital = IsDigital();
	FVector Velocity = FVector::ZeroVector;
	for (const AActor* Target : Context.Targets)
	{
		const APawn* Pawn = Cast<APawn>(Target);
		const UPawnMovementComponent* Movement = Pawn ? Pawn->GetMovementComponent() : nullptr;

		const FVector TargetVelocity = Source == EKzCameraLeadSource::MovementInput && Movement
			? Pawn->GetLastMovementInputVector().GetClampedToMaxSize(1.0) * Movement->GetMaxSpeed()
			: Target->GetVelocity();
		Velocity += bDigital ? TargetVelocity.GetSafeNormal(1.0) : TargetVelocity;
	}
	if (!Context.Targets.IsEmpty())
	{
		Velocity /= Context.Targets.Num();
	}

	// The focus stages run before the aim, so Camera is the view as last seen.
	const FQuat Frame = Space == EKzCameraSpace::Camera ? Context.LastView.Rotation.Quaternion() : GetSpaceRotation(Context, Space);
	const double FullSize = Velocity.Size();
	FVector LocalVelocity = Frame.UnrotateVector(Velocity);
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		if (IgnoredAxes & (1 << Axis))
		{
			LocalVelocity[Axis] = 0.0;
		}
	}
	Velocity = Frame.RotateVector(LocalVelocity);

	// Under 1 cm/s, or a hundredth of a direction; or so little of the push left without the ignored axes that it is within Dead Angle of them.
	const bool bIdle = Velocity.IsNearlyZero(bDigital ? 0.01 : 1.0) || Velocity.Size() < FullSize * FMath::Sin(FMath::DegreesToRadians(DeadAngle));
	if (bDigital)
	{
		Velocity = Velocity.GetSafeNormal();
	}
	IdleTime = bIdle ? IdleTime + Context.DeltaTime : 0.0f;

	if (!bInitialized || Context.bTeleport || MaxLead <= 0.0f)
	{
		DesiredLead = FVector::ZeroVector;
		PeakLead = FVector::ZeroVector;
	}

	// Standing still keeps the lead for a while, or for good when held, so the camera keeps showing where the target was heading.
	const bool bKeepLead = bIdle && (bHoldWhenIdle || IdleTime < ReturnDelay);
	if (bKeepLead)
	{
		DesiredLead = PeakLead;
	}
	else if (MaxLead > 0.0f)
	{
		DesiredLead = GetDesiredLead(Context, Pose, Velocity);

		// Only a longer lead the same way takes over at once; one the other way, such as a full push as the stick bounces past the centre, has to last.
		PeakAge += Context.DeltaTime;
		const bool bLonger = DesiredLead.SizeSquared() >= PeakLead.SizeSquared() && (DesiredLead | PeakLead) >= 0.0;
		if (PeakAge >= LeadReleaseTime || bLonger)
		{
			PeakLead = DesiredLead;
			PeakAge = 0.0f;
		}
	}

	if (!bInitialized || Context.bTeleport)
	{
		Lead = DesiredLead;
		Rate = FVector::ZeroVector;
		bInitialized = true;
	}
	else
	{
		FMath::CriticallyDampedSmoothing(Lead, Rate, DesiredLead, FVector::ZeroVector, Context.DeltaTime, SmoothingTime);
	}

	FKzCameraPose Result = Pose;
	Result.Focus += Lead;
	return Result;
}

FVector UKzCameraModule_LookAhead::GetDesiredLead(const FKzCameraContext& Context, const FKzCameraPose& Pose, const FVector& Velocity) const
{
	const FQuat Axes = Pose.FocusSlackRotation.Quaternion();
	const FVector Offset = Axes.UnrotateVector(Context.TargetLocation - Pose.Focus);
	const FVector Heading = Axes.UnrotateVector(Velocity);
	const double MaxLength = Units == EKzCameraDeadZoneUnits::Screen ? MaxLead * GetHalfViewWidth(Context.LastView, Pose.Focus) : MaxLead;
	const FVector Ahead = Axes.UnrotateVector(IsDigital() ? Velocity * MaxLength : (Velocity * LeadTime).GetClampedToMaxSize(MaxLength));
	FVector Desired = Axes.UnrotateVector(DesiredLead);

	// Moving inside the box leaves the camera be. Pushing a face, the lead counts from the target, so it isn't spent inside the box; heading for
	// a face, or past one the box slid on from, it holds; heading back, it lets go to where the target stands against the face, or to the centre.
	// An axis without slack is always pushed. A round zone has a single face, its edge, which the target reaches and heads out of as a whole.
	bool bAtEdge = false;
	bool bHeadingOutOfEdge = false;
	if (Pose.bFocusSlackRound)
	{
		double DistanceSquared = 0.0;
		double Outward = 0.0;
		double MinRadius = TNumericLimits<double>::Max();
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double Radius = Pose.FocusSlack[Axis];
			if (Radius <= FaceTolerance) continue;

			DistanceSquared += FMath::Square(Offset[Axis] / Radius);
			Outward += Heading[Axis] * Offset[Axis] / FMath::Square(Radius);
			MinRadius = FMath::Min(MinRadius, Radius);
		}
		bAtEdge = DistanceSquared > 0.0 && FMath::Sqrt(DistanceSquared) >= 1.0 - FaceTolerance / MinRadius;
		bHeadingOutOfEdge = Outward > UE_KINDA_SMALL_NUMBER;
	}

	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const bool bSlack = Pose.FocusSlack[Axis] > FaceTolerance;
		const bool bRound = bSlack && Pose.bFocusSlackRound;
		const bool bAtFace = !bSlack || (bRound ? bAtEdge : FMath::Abs(Offset[Axis]) >= Pose.FocusSlack[Axis] - FaceTolerance);
		const bool bHeadingOut = bRound ? bHeadingOutOfEdge : (bSlack ? Heading[Axis] * FMath::Sign(Offset[Axis]) : FMath::Abs(Heading[Axis])) > UE_KINDA_SMALL_NUMBER;

		if (bHeadingOut && bAtFace)
		{
			Desired[Axis] = Offset[Axis] + Ahead[Axis];
		}
		else if (!bHeadingOut)
		{
			// Letting go never leads further than it did: a lead short of the face, or none, isn't pushed out to it.
			const bool bPastTarget = bAtFace && Desired[Axis] * Offset[Axis] > 0.0;
			Desired[Axis] = bPastTarget ? FMath::Sign(Offset[Axis]) * FMath::Min(FMath::Abs(Offset[Axis]), FMath::Abs(Desired[Axis])) : 0.0;
		}
	}

	return Axes.RotateVector(Desired);
}

void UKzCameraModule_LookAhead::DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const
{
	if (!In.Focus.Equals(Out.Focus, 0.1))
	{
		DrawDebugDirectionalArrow(GetWorld(), In.Focus, Out.Focus, 30.0f, FColor::Green, false, -1.0f, SDPG_Foreground, DebugThickness);
	}
}

UKzCameraModule_Limits::UKzCameraModule_Limits()
{
	Stage = EKzCameraStage::Limit;
	bHasState = true;
}

void UKzCameraModule_Limits::InheritState_Implementation(const UKzCameraModule* From)
{
	const ThisClass* Other = Cast<ThisClass>(From);
	if (!Other || !Other->bInitialized)
	{
		bInitialized = false;
		return;
	}

	Position = Other->Position;
	bInitialized = true;
}

FKzCameraPose UKzCameraModule_Limits::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	FVector Goal = Pose.Focus;

	UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this);
	if (!Registry) return Pose;

	// Inside the confining limits the target is in, the nearest point of a convex shape moves without jumps, so it needs no memory.
	double BestDistSq = TNumericLimits<double>::Max();
	FVector Confined = Goal;
	Registry->ForEach<AKzCameraLimit>([&](const AKzCameraLimit* Limit)
	{
		if (!Limit->bEnabled || !Limit->IsConfining(Context.TargetLocation)) return;

		const FVector Closest = Limit->GetShape(true).GetClosestPoint(Limit->ShapeComponent->GetComponentLocation(), Limit->ShapeComponent->GetComponentQuat(), Goal);
		const double DistSq = FVector::DistSquared(Closest, Goal);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Confined = Closest;
		}
	});
	Goal = Confined;

	if (!bInitialized || Context.bTeleport)
	{
		Position = Goal;
		bInitialized = true;
	}

	// Only blocking limits whose bounds reach the move are tested: sliding never takes the focus farther than the move itself.
	FBox Reach(ForceInit);
	Reach += Position;
	Reach += Goal;
	Reach = Reach.ExpandBy(FVector::Dist(Position, Goal) + LimitSkin);

	TArray<FLimitShape, TInlineAllocator<8>> Blockers;
	Registry->ForEach<AKzCameraLimit>([&](const AKzCameraLimit* Limit)
	{
		if (!Limit->bEnabled || Limit->Mode != EKzCameraLimitMode::Block) return;

		const FBox Bounds = Limit->GetBounds();
		if (!Bounds.Intersect(Reach)) return;

		const FKzShapeInstance Shape = Limit->GetShape(true);
		if (Shape.IsValid())
		{
			Blockers.Add({ Shape, Limit->ShapeComponent->GetComponentLocation(), Limit->ShapeComponent->GetComponentQuat(), Bounds });
		}
	});

	// The focus moves on from where the limits left it, so one deep inside a shape stays at the face it came in by.
	Position = Sweep(PushOut(Position, Blockers), Goal, Blockers);

	FKzCameraPose Result = Pose;
	Result.Focus = Position;
	return Result;
}

void UKzCameraModule_Limits::DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const
{
	UKzRegistrySubsystem* Registry = UKzRegistrySubsystem::Get(this);
	if (!Registry) return;

	const UWorld* World = GetWorld();
	Registry->ForEach<AKzCameraLimit>([&](const AKzCameraLimit* Limit)
	{
		const FKzShapeInstance Shape = Limit->GetShape(true);
		if (!Limit->bEnabled || !Shape.IsValid()) return;

		const FColor Color = Limit->Mode == EKzCameraLimitMode::Block ? FColor::Red : Limit->IsConfining(Context.TargetLocation) ? FColor::Green : FColor::Silver;
		DrawDebugShape(World, Limit->ShapeComponent->GetComponentLocation(), Limit->ShapeComponent->GetComponentQuat(), Shape, Color, false, -1.0f, SDPG_Foreground, DebugThickness);
	});

	if (!In.Focus.Equals(Out.Focus))
	{
		DrawDebugLine(World, In.Focus, Out.Focus, FColor::Red, false, -1.0f, SDPG_Foreground, DebugThickness);
	}
}

UKzCameraModule_Lag::UKzCameraModule_Lag()
{
	Stage = EKzCameraStage::Smooth;
	bHasState = true;
}

void UKzCameraModule_Lag::InheritState_Implementation(const UKzCameraModule* From)
{
	const ThisClass* Other = Cast<ThisClass>(From);
	if (!Other || !Other->bInitialized)
	{
		bInitialized = false;
		return;
	}

	Position = Other->Position;
	Velocity = Other->Velocity;
	bInitialized = true;
}

FKzCameraPose UKzCameraModule_Lag::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	const float DeltaTime = Context.DeltaTime;

	if (!bInitialized || Context.bTeleport)
	{
		Position = Pose.Focus;
		Velocity = FVector::ZeroVector;
		bInitialized = true;
	}
	else if (DeltaTime > UE_KINDA_SMALL_NUMBER)
	{
		FVector Smoothed = Position;
		FVector SmoothedVelocity = Velocity;
		FMath::CriticallyDampedSmoothing(Smoothed, SmoothedVelocity, Pose.Focus, FVector::ZeroVector, DeltaTime, LagTime);

		if (MaxSpeed <= 0.0f && MaxAcceleration <= 0.0f)
		{
			Position = Smoothed;
			Velocity = SmoothedVelocity;
		}
		else
		{
			// The smoothing says where to go; the caps say how fast it may get there.
			FVector NewVelocity = (Smoothed - Position) / DeltaTime;

			if (MaxAcceleration > 0.0f)
			{
				NewVelocity = Velocity + (NewVelocity - Velocity).GetClampedToMaxSize(MaxAcceleration * DeltaTime);

				// Never faster than what can still stop on the target, nor than what reaches it this frame: overshooting
				// it near rest would swing the focus back and forth around it.
				const double Remaining = FVector::Dist(Position, Pose.Focus);
				NewVelocity = NewVelocity.GetClampedToMaxSize(FMath::Min(FMath::Sqrt(2.0 * MaxAcceleration * Remaining), Remaining / DeltaTime));
			}

			if (MaxSpeed > 0.0f)
			{
				NewVelocity = NewVelocity.GetClampedToMaxSize(MaxSpeed);
			}

			Velocity = NewVelocity;
			Position += Velocity * DeltaTime;
		}
	}

	FKzCameraPose Result = Pose;
	Result.Focus = Position;
	return Result;
}

UKzCameraModule_SplineOffset::UKzCameraModule_SplineOffset()
{
	Stage = EKzCameraStage::Anchor;
}

FKzCameraPose UKzCameraModule_SplineOffset::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	const UKzSplineFollowerComponent* SplineFollower = Context.Follower;
	const USplineComponent* Spline = SplineFollower ? SplineFollower->GetSpline() : nullptr;
	if (!Spline) return Pose;

	float Distance = SplineFollower->GetCurrentDistance() + Offset;
	if (!Spline->IsClosedLoop())
	{
		Distance = FMath::Clamp(Distance, 0.0f, Spline->GetSplineLength());
	}

	const FTransform CameraTransform = Context.CameraRelative * SplineFollower->GetTransformAtDistance(Distance);

	FKzCameraPose Result = Pose;
	Result.Location = CameraTransform.GetLocation();
	Result.Rotation = CameraTransform.Rotator();
	return Result;
}

UKzCameraModule_Follow::UKzCameraModule_Follow()
{
	Stage = EKzCameraStage::Anchor;
}

FKzCameraPose UKzCameraModule_Follow::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	const FVector AnchorLocation = Context.Anchor.GetLocation();

	FVector HangingPoint = Pose.Focus;
	if (bLockX) HangingPoint.X = AnchorLocation.X;
	if (bLockY) HangingPoint.Y = AnchorLocation.Y;
	if (bLockZ) HangingPoint.Z = AnchorLocation.Z;

	const FTransform CameraTransform = Context.CameraRelative * FTransform(Context.Anchor.GetRotation(), HangingPoint);

	FKzCameraPose Result = Pose;
	Result.Location = CameraTransform.GetLocation();
	Result.Rotation = CameraTransform.Rotator();
	return Result;
}

UKzCameraModule_PositionOffset::UKzCameraModule_PositionOffset()
{
	Stage = EKzCameraStage::Offset;
}

FKzCameraPose UKzCameraModule_PositionOffset::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	FKzCameraPose Result = Pose;
	Result.Location += GetSpaceRotation(Context, Space).RotateVector(Offset);
	return Result;
}

UKzCameraModule_Push::UKzCameraModule_Push()
{
	Stage = EKzCameraStage::Push;
}

FKzCameraPose UKzCameraModule_Push::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	const FVector Point = Toward == EKzCameraPushToward::Target ? Context.TargetLocation : Pose.Focus;
	FKzCameraPose Result = Pose;
	Result.Location += (Point - Pose.Location) * (Amount / 100.0f);

	// The shortest turn toward the point, which keeps the roll
	const FVector ToPoint = (Point - Result.Location).GetSafeNormal();
	if (Turn > 0.0f && !ToPoint.IsZero())
	{
		const FQuat Rotation = Pose.Rotation.Quaternion();
		const FQuat FullTurn = FQuat::FindBetweenNormals(Rotation.GetForwardVector(), ToPoint);
		Result.Rotation = (FQuat::Slerp(FQuat::Identity, FullTurn, Turn / 100.0f) * Rotation).Rotator();
	}
	return Result;
}

FVector UKzCameraModule_Pan::GetPlaneNormal(const FKzCameraContext& Context, const FKzCameraPose& Pose) const
{
	return (PlaneNormal.IsNearlyZero() ? Pose.Rotation.Vector() : Context.Reference.TransformVectorNoScale(PlaneNormal)).GetSafeNormal();
}

FKzCameraPose UKzCameraModule_Pan::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	// How far the focus is from where the camera hangs, flattened onto the pan plane.
	const FVector Normal = GetPlaneNormal(Context, Pose);
	FVector Pan = Pose.Focus - Context.Anchor.GetLocation();
	Pan -= Normal * FVector::DotProduct(Pan, Normal);

	// Eases into MaxDistance instead of hitting it, so the camera slows down near the limit.
	const double Length = Pan.Size();
	if (MaxDistance > 0.0f && Length > UE_KINDA_SMALL_NUMBER)
	{
		Pan *= MaxDistance * FMath::Tanh(Length / MaxDistance) / Length;
	}

	FKzCameraPose Result = Pose;
	Result.Location += Pan;
	return Result;
}

void UKzCameraModule_Pan::DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const
{
	if (MaxDistance <= 0.0f) return;

	FVector AxisY;
	FVector AxisZ;
	GetPlaneNormal(Context, In).FindBestAxisVectors(AxisY, AxisZ);
	DrawDebugCircle(GetWorld(), Context.Anchor.GetLocation(), MaxDistance, 32, FColor::Orange, false, -1.0f, SDPG_Foreground, DebugThickness, AxisY, AxisZ, false);
}

UKzCameraModule_Arm::UKzCameraModule_Arm()
{
	Stage = EKzCameraStage::Distance;
}

FKzCameraPose UKzCameraModule_Arm::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	// Forwards or back along its direction until the focus is Length deep, but no farther than MaxDistance from where the camera hangs.
	const FVector Forward = GetArmDirection(Context, Space, Axes);
	if (Forward.IsZero()) return Pose;

	double Travel = FVector::DotProduct(Pose.Focus - Pose.Location, Forward) - Length;
	if (MaxDistance > 0.0f)
	{
		Travel = FMath::Clamp(Travel, -static_cast<double>(MaxDistance), static_cast<double>(MaxDistance));
	}

	FKzCameraPose Result = Pose;
	Result.Location += Forward * Travel;
	return Result;
}

void UKzCameraModule_Arm::DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const
{
	const FVector Forward = GetArmDirection(Context, Space, Axes);
	if (Forward.IsZero()) return;

	const UWorld* World = GetWorld();
	DrawDebugLine(World, Out.Location, Out.Location + Forward * Length, FColor(0, 128, 255), false, -1.0f, SDPG_Foreground, DebugThicknessFromCamera);

	// How far the arm may move the camera, around where it hangs.
	if (MaxDistance > 0.0f)
	{
		const FVector Back = In.Location - Forward * MaxDistance;
		const FVector Front = In.Location + Forward * MaxDistance;
		DrawDebugLine(World, Back, Front, FColor(0, 64, 160), false, -1.0f, SDPG_Foreground, DebugThicknessFromCamera);
		DrawDebugPoint(World, Back, 8.0f, FColor(0, 64, 160), false, -1.0f, SDPG_Foreground);
		DrawDebugPoint(World, Front, 8.0f, FColor(0, 64, 160), false, -1.0f, SDPG_Foreground);
	}
}

UKzCameraModule_FrameGroup::UKzCameraModule_FrameGroup()
{
	Stage = EKzCameraStage::Frame;
	bHasState = true;
}

void UKzCameraModule_FrameGroup::InheritState_Implementation(const UKzCameraModule* From)
{
	const ThisClass* Other = Cast<ThisClass>(From);
	if (!Other || !Other->bInitialized)
	{
		bInitialized = false;
		return;
	}

	Extra = Other->Extra;
	Rate = Other->Rate;
	bInitialized = true;
}

FKzCameraPose UKzCameraModule_FrameGroup::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	const FVector Direction = GetArmDirection(Context, Space, Axes);
	if (Direction.IsZero() || Context.Targets.IsEmpty()) return Pose;

	// Every target and every side of the screen asks for the camera to move back at least so much: the farthest ask wins.
	const FScreenProjection Projection = GetScreenProjection(Context);
	const FVector2D Limit = FVector2D::UnitVector - ScreenEdgePadding * 2.0;
	const FQuat View = Context.View.Quaternion();
	const FVector Move = View.UnrotateVector(Direction);

	double Needed = 0.0;
	for (const AActor* Target : Context.Targets)
	{
		Needed = FMath::Max(Needed, GetMoveToFit(View.UnrotateVector(Target->GetTargetLocation() - Pose.Location), Move, Projection, Limit));
	}

	const double Depth = FVector::DotProduct(Pose.Focus - Pose.Location, Direction);
	const double Desired = FMath::Clamp(Needed, 0.0, FMath::Max(MaxLength - Depth, 0.0));

	if (!bInitialized || Context.bTeleport)
	{
		Extra = Desired;
		Rate = 0.0;
		bInitialized = true;
	}
	else
	{
		FMath::CriticallyDampedSmoothing(Extra, Rate, Desired, 0.0, Context.DeltaTime, SmoothingTime);
	}

	FKzCameraPose Result = Pose;
	Result.Location -= Direction * Extra;
	return Result;
}

void UKzCameraModule_FrameGroup::DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const
{
	// The screen less the margin, drawn at the focus's depth: on screen it should sit exactly that far in from each edge.
	const FScreenProjection Projection = GetScreenProjection(Context);
	const FVector2D Limit = FVector2D::UnitVector - ScreenEdgePadding * 2.0;
	const FQuat View = Context.View.Quaternion();
	const double Depth = FVector::DotProduct(Out.Focus - Out.Location, View.GetForwardVector());
	if (Depth <= 1.0) return;

	const auto Corner = [&](double SideX, double SideY)
	{
		const double Right = (SideX * Limit.X - Projection.Center.X) / Projection.Scale.X * Depth;
		const double Up = (SideY * Limit.Y - Projection.Center.Y) / Projection.Scale.Y * Depth;
		return Out.Location + View.RotateVector(FVector(Depth, Right, Up));
	};

	const UWorld* World = GetWorld();
	const FVector Corners[4] = { Corner(-1.0, -1.0), Corner(1.0, -1.0), Corner(1.0, 1.0), Corner(-1.0, 1.0) };
	for (int32 Index = 0; Index < 4; ++Index)
	{
		DrawDebugLine(World, Corners[Index], Corners[(Index + 1) % 4], FColor::Orange, false, -1.0f, SDPG_Foreground, DebugThickness);
	}

	// Each target, green while it fits and red once the camera can't go back far enough for it.
	for (const AActor* Target : Context.Targets)
	{
		const FVector Location = Target->GetTargetLocation();
		const bool bFits = GetMoveToFit(View.UnrotateVector(Location - Out.Location), FVector::ZeroVector, Projection, Limit) <= 0.0;
		DrawDebugPoint(World, Location, 12.0f, bFits ? FColor::Green : FColor::Red, false, -1.0f, SDPG_Foreground);
	}
}

UKzCameraModule_LookAt::UKzCameraModule_LookAt()
{
	Stage = EKzCameraStage::Aim;
}

FKzCameraPose UKzCameraModule_LookAt::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	FKzCameraPose Result = Pose;

	if (Mode == EKzCameraLookAt::Direction)
	{
		if (!Direction.IsNearlyZero())
		{
			Result.Rotation = GetSpaceRotation(Context, Space).RotateVector(Direction).Rotation();
		}
		return Result;
	}

	FVector LookLocation;
	if (Mode == EKzCameraLookAt::Target)
	{
		if (!Context.Target) return Result;
		LookLocation = Context.TargetLocation + TargetOffset;
	}
	else if (Mode == EKzCameraLookAt::Focus)
	{
		LookLocation = Pose.Focus + TargetOffset;
	}
	else
	{
		if (!PointSource.IsValid())
		{
			// Without a pick the reference would fall back to the module's own component; the offset is a world location instead.
			const bool bPicked = Point.OverrideActor || !Point.ComponentName.IsNone();
			PointSource = bPicked ? Point.ToTransformSource(this) : FKzTransformSource(Point.GetRelativeTransform());
		}
		LookLocation = PointSource.GetLocation();
	}

	const FVector ToLook = LookLocation - Pose.Location;
	if (!ToLook.IsNearlyZero())
	{
		Result.Rotation = ToLook.Rotation();
	}

	return Result;
}

#if WITH_EDITOR
void UKzCameraModule_LookAt::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	PointSource.Invalidate();
}
#endif

UKzCameraModule_RotationLimit::UKzCameraModule_RotationLimit()
{
	Stage = EKzCameraStage::Constraint;
}

FQuat UKzCameraModule_RotationLimit::GetBase(const FKzCameraContext& Context) const
{
	if (Base == EKzCameraRotationBase::World && !Direction.IsNearlyZero())
	{
		return Direction.Rotation().Quaternion();
	}
	return Context.Rest.Quaternion();
}

FKzCameraPose UKzCameraModule_RotationLimit::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	const FQuat BaseRotation = GetBase(Context);
	const FVector Local = BaseRotation.UnrotateVector(Pose.Rotation.Vector());

	double Yaw = MaxYaw > 0.0f ? FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X)) : 0.0;
	double Pitch = MaxPitch > 0.0f ? FMath::RadiansToDegrees(FMath::Atan2(Local.Z, FVector2D(Local.X, Local.Y).Size())) : 0.0;

	// Outside the ellipse, both angles scale back onto it.
	const double Ellipse = (MaxYaw > 0.0f ? FMath::Square(Yaw / MaxYaw) : 0.0) + (MaxPitch > 0.0f ? FMath::Square(Pitch / MaxPitch) : 0.0);
	if (Ellipse > 1.0)
	{
		const double Scale = 1.0 / FMath::Sqrt(Ellipse);
		Yaw *= Scale;
		Pitch *= Scale;
	}

	FRotator Limited = (BaseRotation * FRotator(Pitch, Yaw, 0.0).Quaternion()).Rotator();
	Limited.Roll = Pose.Rotation.Roll;

	FKzCameraPose Result = Pose;
	Result.Rotation = Limited;
	return Result;
}

void UKzCameraModule_RotationLimit::DrawDebug(const FKzCameraContext& Context, const FKzCameraPose& In, const FKzCameraPose& Out) const
{
	constexpr double Length = 300.0;
	constexpr int32 Segments = 32;

	const UWorld* World = GetWorld();
	const FQuat BaseRotation = GetBase(Context);

	// The cone's rim, with four ribs from the camera.
	FVector Previous = FVector::ZeroVector;
	for (int32 Index = 0; Index <= Segments; ++Index)
	{
		const double Angle = 2.0 * UE_DOUBLE_PI * Index / Segments;
		const FRotator Edge(MaxPitch * FMath::Sin(Angle), MaxYaw * FMath::Cos(Angle), 0.0);
		const FVector Point = Out.Location + BaseRotation.RotateVector(Edge.Vector()) * Length;

		if (Index > 0)
		{
			DrawDebugLine(World, Previous, Point, FColor::Magenta, false, -1.0f, SDPG_Foreground, DebugThickness);
		}
		if (Index % (Segments / 4) == 0)
		{
			DrawDebugLine(World, Out.Location, Point, FColor::Magenta, false, -1.0f, SDPG_Foreground, DebugThicknessFromCamera);
		}
		Previous = Point;
	}

	DrawDebugLine(World, Out.Location, Out.Location + Out.Rotation.Vector() * Length, FColor::Magenta, false, -1.0f, SDPG_Foreground, DebugThicknessFromCamera);
}

UKzCameraModule_RotationOffset::UKzCameraModule_RotationOffset()
{
	Stage = EKzCameraStage::Rotation;
}

FKzCameraPose UKzCameraModule_RotationOffset::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	FKzCameraPose Result = Pose;
	Result.Rotation = (Pose.Rotation.Quaternion() * Offset.Quaternion()).Rotator();
	return Result;
}

UKzCameraModule_Shake::UKzCameraModule_Shake()
{
	Stage = EKzCameraStage::Shake;
	bHasState = true;
}

FKzCameraPose UKzCameraModule_Shake::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	Time += Context.DeltaTime;

	// One stretch of noise per channel, far apart so they don't move together
	auto Noise = [this](int32 Channel, float AxisFrequency)
	{
		return FMath::PerlinNoise1D(Time * (bFrequencyPerAxis ? AxisFrequency : Frequency) + Channel * 37.17f);
	};

	FKzCameraPose Result = Pose;
	const FVector Move(Noise(0, LocationFrequency.X) * LocationAmplitude.X, Noise(1, LocationFrequency.Y) * LocationAmplitude.Y, Noise(2, LocationFrequency.Z) * LocationAmplitude.Z);
	const FRotator Turn(Noise(3, RotationFrequency.Pitch) * RotationAmplitude.Pitch, Noise(4, RotationFrequency.Yaw) * RotationAmplitude.Yaw, Noise(5, RotationFrequency.Roll) * RotationAmplitude.Roll);
	Result.Location += Pose.Rotation.RotateVector(Move);
	Result.Rotation = (Pose.Rotation.Quaternion() * Turn.Quaternion()).Rotator();
	return Result;
}

UKzCameraModule_FieldOfView::UKzCameraModule_FieldOfView()
{
	Stage = EKzCameraStage::Lens;
}

FKzCameraPose UKzCameraModule_FieldOfView::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	FKzCameraPose Result = Pose;
	Result.FieldOfView = FieldOfView;
	return Result;
}

UKzCameraModule_DepthOfField::UKzCameraModule_DepthOfField()
{
	Stage = EKzCameraStage::Lens;
}

FKzCameraPose UKzCameraModule_DepthOfField::Evaluate_Implementation(const FKzCameraContext& Context, const FKzCameraPose& Pose)
{
	FKzCameraPose Result = Pose;

	if (Focus == EKzCameraFocus::Distance)
	{
		Result.FocusDistance = FocusDistance;
	}
	else if (Context.Target)
	{
		Result.FocusDistance = FVector::Dist(Pose.Location, Context.TargetLocation);
	}
	else
	{
		return Result;
	}

	Result.Aperture = Aperture;
	return Result;
}