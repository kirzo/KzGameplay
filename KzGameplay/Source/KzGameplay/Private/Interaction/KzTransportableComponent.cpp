// Copyright 2026 kirzo

#include "Interaction/KzTransportableComponent.h"
#include "Collision/KzGroupSweep.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "Input/KzInputTags.h"
#include "Input/Modifiers/KzInputModifier_Capture.h"
#include "Interaction/KzHoldProfile.h"
#include "Interaction/KzInteractableComponent.h"
#include "Interaction/KzInteractionTags.h"
#include "Interaction/KzInteractorComponent.h"
#include "Math/KzMath.h"
#include "ScriptableContext.h"
#include "ScriptableTasks/ScriptableActionRunner.h"

namespace
{
	// How long a holder takes to close the gap to their spot, on top of keeping up with it
	constexpr double FollowTime = 0.1;

	// How long what holds a dragged object back takes to show in its speed, so one frame of contact does not stop it
	constexpr double ResistanceSmoothTime = 0.1;

	// Closer than this to what they grabbed, a holder has no way to face
	constexpr double MinFacingDistance = 5.0;
}

UKzTransportableComponent::UKzTransportableComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

	// The holders' movement waits for this, and would be taken with it past the start of physics, with whatever waits for that movement
	PrimaryComponentTick.TickGroup = TG_PrePhysics;

	HoldAction.AddContextProperty<AActor*>(TEXT("Owner"));
	HoldAction.AddContextProperty<UKzTransportableComponent*>(TEXT("Self"));
	HoldAction.AddContextProperty<AActor*>(TEXT("Holder"));
	HoldAction.AddContextProperty<UKzInteractableComponent*>(TEXT("Interactable"));
}

void UKzTransportableComponent::BeginPlay()
{
	Super::BeginPlay();

	MovedPrimitive = Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent());
	if (!MovedPrimitive)
	{
		return;
	}

	// Left alone it is a body like any other: the floor bears it, ropes and characters push it and it falls off edges
	MovedPrimitive->SetSimulatePhysics(true);

	// A centre of mass near its bottom rights it whenever it tips. Only its height changes: the offset is in the body's unscaled local space
	FBodyInstance* Body = MovedPrimitive->GetBodyInstance();
	if (Body && Body->IsValidBodyInstance())
	{
		const FBoxSphereBounds Local = MovedPrimitive->CalcLocalBounds();
		const double TargetZ = Local.Origin.Z - Local.BoxExtent.Z + 2.0 * Local.BoxExtent.Z * CenterOfMassHeight;
		const FVector Center = MovedPrimitive->GetComponentTransform().InverseTransformPosition(MovedPrimitive->GetCenterOfMass());
		MovedPrimitive->SetCenterOfMass(Body->COMNudge + FVector(0.0, 0.0, TargetZ - Center.Z));
		Mass = MovedPrimitive->GetMass();
	}
}

void UKzTransportableComponent::OnInteractionBegun_Implementation(UKzInteractorComponent* Interactor, UKzInteractableComponent* Interactable, const FKzInteraction& Interaction)
{
	AActor* Owner = GetOwner();
	AActor* Avatar = Interactor ? Interactor->GetOwner() : nullptr;
	if (!Avatar || !MovedPrimitive)
	{
		return;
	}

	const FVector OwnerLocation = Owner->GetActorLocation();
	if (!bLifted)
	{
		Yaw = FKzMath::GetUprightYaw(Owner->GetActorQuat());
	}

	if (Holders.IsEmpty())
	{
		LastImpulse = FVector::ZeroVector;
		Resistance = 0.0;
		PushedMass = 0.0f;

		// Nobody holds it, so it simulates: read now, as its mass may have changed since BeginPlay
		if (MovedPrimitive->IsSimulatingPhysics())
		{
			Mass = MovedPrimitive->GetMass();
		}
	}

	// Where the interaction spot is now, which is where they walked to, or without one wherever they are. Measured with the heading alone,
	// so they keep that place as the object rights itself between their hands or drags along tipped
	FKzTransformSource Spot;
	const bool bHasSpot = Interactable && Interactable->GetInteractionSpot(Spot, Avatar);
	FVector LocalSpot = GetYawQuat().UnrotateVector((bHasSpot ? Spot.GetLocation() : Avatar->GetActorLocation()) - OwnerLocation);
	LocalSpot.Z = 0.0;

	// They face the way the spot does; without one, what they grabbed, which the object's centre may not line up with
	const FVector ToGrip = (Interactable ? Interactable->GetComponentLocation() : OwnerLocation) - Avatar->GetActorLocation();
	const double Facing = bHasSpot ? FKzMath::GetUprightYaw(Spot.GetTransform().GetRotation())
		: ToGrip.SizeSquared2D() > FMath::Square(MinFacingDistance) ? ToGrip.Rotation().Yaw : Avatar->GetActorRotation().Yaw;

	// How they carry it, from their hold profile for its style; without a profile, as one does by default
	const UKzHoldProfile* Profile = Interactor->HoldProfile ? Interactor->HoldProfile.Get() : GetDefault<UKzHoldProfile>();
	const FKzHoldPose& Pose = Profile->GetPose(HoldStyle);

	// What they hold it by: what they walked up to, or with no spot its middle, as they hold it by the middle of its nearest side
	const double GripHeight = bHasSpot && Interactable ? Owner->GetActorQuat().UnrotateVector(Interactable->GetComponentLocation() - OwnerLocation).Z
		: (MovedPrimitive->CalcLocalBounds().Origin * MovedPrimitive->GetComponentScale()).Z;

	// A second pair of hands stops it coming to the first one's: it stays where it got to
	HandsSpot.Reset();

	FKzTransportHolder& Holder = Holders.AddDefaulted_GetRef();
	Holder.Avatar = Avatar;
	Holder.Capture = NewObject<UKzInputModifier_Capture>(this);
	Holder.LocalSpot = LocalSpot;
	Holder.LocalFacing = FMath::FindDeltaAngleDegrees(Yaw, Facing);
	Holder.HeightOffset = (bLifted ? BaseZ : OwnerLocation.Z) - Avatar->GetActorLocation().Z;
	Holder.bHasSpot = bHasSpot;
	Holder.Reach = Pose.Reach;
	Holder.HandHeight = Pose.Height;
	Holder.HandSocket = Pose.Socket;
	Holder.GripHeight = GripHeight;

	// The holder's input stops moving them and becomes the object's intent instead, their hands are busy, and Input.Cancel lets go
	Interaction.PushInputModifier(Avatar, KzTags::Input::Move, Holder.Capture);
	Interaction.GrantTag(Avatar, KzTags::Interaction::State_Transporting);
	Interaction.SetCancelable();

	// Holder and object walk through each other, and the holder moves after it every frame to follow where it went
	APawn* Pawn = Cast<APawn>(Avatar);
	UPrimitiveComponent* PawnRoot = Pawn ? Cast<UPrimitiveComponent>(Pawn->GetRootComponent()) : nullptr;
	UPawnMovementComponent* Movement = Pawn ? Pawn->GetMovementComponent() : nullptr;

	MovedPrimitive->IgnoreActorWhenMoving(Avatar, true);
	if (PawnRoot)
	{
		PawnRoot->IgnoreActorWhenMoving(Owner, true);
	}
	if (Movement)
	{
		Movement->AddTickPrerequisiteComponent(this);
	}

	TWeakObjectPtr<UKzTransportableComponent> WeakThis(this);
	TWeakObjectPtr<AActor> WeakOwner(Owner);
	TWeakObjectPtr<AActor> WeakAvatar(Avatar);
	TWeakObjectPtr<UPrimitiveComponent> WeakRoot(PawnRoot);
	TWeakObjectPtr<UPawnMovementComponent> WeakMovement(Movement);
	Interaction.AddCleanup([WeakThis, WeakOwner, WeakAvatar, WeakRoot, WeakMovement]
	{
		if (WeakRoot.IsValid())
		{
			WeakRoot->IgnoreActorWhenMoving(WeakOwner.Get(), false);
		}

		if (WeakMovement.IsValid())
		{
			WeakMovement->RemoveTickPrerequisiteComponent(WeakThis.Get());
		}

		if (UKzTransportableComponent* Transportable = WeakThis.Get())
		{
			Transportable->RemoveHolder(WeakAvatar.Get());
		}
	});

	HoldAction.SetContextProperty(TEXT("Owner"), Owner);
	HoldAction.SetContextProperty(TEXT("Self"), this);
	HoldAction.SetContextProperty(TEXT("Holder"), Avatar);
	HoldAction.SetContextProperty(TEXT("Interactable"), Interactable);
	HoldAction.Run(this);

	// Their own pose for it, a copy each, stopped when they let go
	if (!Pose.Pose.Tasks.IsEmpty())
	{
		FScriptableContext Context;
		Context.SetProperty(TEXT("Owner"), Owner);
		Context.SetProperty(TEXT("Self"), this);
		Context.SetProperty(TEXT("Holder"), Avatar);
		Context.SetProperty(TEXT("Interactable"), Interactable);

		TWeakObjectPtr<UScriptableActionRunner> WeakRunner(FScriptableAction::RunCopy(this, Pose.Pose, Context));
		Interaction.AddCleanup([WeakRunner]
		{
			if (WeakRunner.IsValid())
			{
				WeakRunner->Cancel();
			}
		});
	}

	SetComponentTickEnabled(true);
	OnHoldersChanged.Broadcast(Holders.Num(), bLifted);

	// A new pair of hands may be what it took to lift it
	UpdateLift();
}

void UKzTransportableComponent::RemoveHolder(AActor* Avatar)
{
	if (Avatar)
	{
		if (MovedPrimitive)
		{
			MovedPrimitive->IgnoreActorWhenMoving(Avatar, false);
		}
		SetHolderLoad(*Avatar, 0.0f);
	}

	// A cleanup that comes after its holder was already dropped finds nothing, and must not let the object go a second time
	if (Holders.RemoveAll([Avatar](const FKzTransportHolder& Holder) { return Holder.Avatar == Avatar || !IsValid(Holder.Avatar); }) == 0)
	{
		return;
	}
	HandsSpot.Reset();

	if (Holders.IsEmpty())
	{
		SetComponentTickEnabled(false);
		if (bLifted && IsValid(MovedPrimitive))
		{
			SetDown();
		}
	}

	OnHoldersChanged.Broadcast(Holders.Num(), bLifted);

	// The ones left may not be enough to keep it up
	UpdateLift();
}

void UKzTransportableComponent::UpdateLift()
{
	if (!IsValid(MovedPrimitive) || Holders.IsEmpty())
	{
		return;
	}

	const bool bCanHold = bCanLift && GetTotalStrength() >= Mass;
	if (bCanHold != bLifted)
	{
		if (bCanHold)
		{
			Lift();
		}
		else
		{
			SetDown();
		}
		OnHoldersChanged.Broadcast(Holders.Num(), bLifted);
	}
}

void UKzTransportableComponent::Lift()
{
	// Picked up in the pose it rests in, it eases level from there, and its weight goes to its holders
	const FQuat Rotation = GetOwner()->GetActorQuat();
	Yaw = FKzMath::GetUprightYaw(Rotation);
	PushedMass = 0.0f;

	MovedPrimitive->ComponentVelocity = FVector::ZeroVector;
	MovedPrimitive->SetSimulatePhysics(false);
	bLifted = true;

	// Where it rests upright on whatever its lowest point touches, as it may lie tipped on its side
	const FBoxSphereBounds Local = MovedPrimitive->CalcLocalBounds();
	BaseZ = MovedPrimitive->Bounds.GetBox().Min.Z - (Local.Origin.Z - Local.BoxExtent.Z) * MovedPrimitive->GetComponentScale().Z;
	ResetHeightOffsets();

	// A lone holder who grabbed it where they stood has it come to their hands, turning to face them as it rights itself
	if (Holders.Num() == 1 && !Holders[0].bHasSpot)
	{
		ComeToHands(Holders[0]);
	}
	Tilt = Rotation * GetYawQuat().Inverse();
}

void UKzTransportableComponent::ComeToHands(FKzTransportHolder& Holder)
{
	// Its box as it will stand once upright, in its heading's frame and in world units, so it compares with distances in the world
	const FBoxSphereBounds Local = MovedPrimitive->CalcLocalBounds();
	const FVector Scale = MovedPrimitive->GetComponentScale();
	const FVector Half = (Local.BoxExtent * Scale).GetAbs();
	const FVector Center = Local.Origin * Scale;
	const FVector OwnerLocation = GetOwner()->GetActorLocation();
	const FVector HolderLocation = Holder.Avatar->GetActorLocation();
	const FVector Offset = GetYawQuat().UnrotateVector(HolderLocation - OwnerLocation) - Center;

	// The side they are furthest out from turns to face them
	FVector Normal = FVector::ZeroVector;
	if (FMath::Abs(Offset.X) - Half.X > FMath::Abs(Offset.Y) - Half.Y)
	{
		Normal.X = Offset.X >= 0.0 ? 1.0 : -1.0;
	}
	else
	{
		Normal.Y = Offset.Y >= 0.0 ? 1.0 : -1.0;
	}
	const double SideYaw = Normal.Rotation().Yaw;
	const FVector ToHolder = HolderLocation - OwnerLocation - GetYawQuat().RotateVector(Center);
	Yaw = FRotator::NormalizeAxis(ToHolder.Rotation().Yaw - SideYaw);

	// They stay where they are, facing it, and it moves until that side is at their reach
	FVector Spot = GetYawQuat().UnrotateVector(HolderLocation - OwnerLocation);
	Spot.Z = 0.0;
	Holder.LocalSpot = Spot;
	Holder.LocalFacing = FRotator::NormalizeAxis(SideYaw + 180.0);
	HandsSpot = FVector(Center.X, Center.Y, 0.0) + Normal * ((Normal.X != 0.0 ? Half.X : Half.Y) + Holder.Reach);
}

double UKzTransportableComponent::GetHandsZ(const FKzTransportHolder& Holder) const
{
	// Carried alone, their hands may ride on a bone, so the object moves with their body
	const ACharacter* Character = Holders.Num() == 1 && !Holder.HandSocket.IsNone() ? Cast<ACharacter>(Holder.Avatar) : nullptr;
	const USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
	if (Mesh && Mesh->DoesSocketExist(Holder.HandSocket))
	{
		return Mesh->GetSocketLocation(Holder.HandSocket).Z + Holder.HandHeight;
	}
	return Holder.Avatar->GetActorLocation().Z - Holder.Avatar->GetSimpleCollisionHalfHeight() + Holder.HandHeight;
}

void UKzTransportableComponent::SetDown()
{
	// Measured from where it comes to rest, not from up in their hands, or the lift would count against BreakDistance while dragged
	ResetHeightOffsets();

	// A body again: it keeps the speed it was carried at and falls, its low centre of mass setting it upright, and the floor bears it
	bLifted = false;
	HandsSpot.Reset();
	MovedPrimitive->SetSimulatePhysics(true);
	MovedPrimitive->SetPhysicsLinearVelocity(MovedPrimitive->ComponentVelocity);

	LastImpulse = FVector::ZeroVector;
	Resistance = 0.0;
	for (const FKzTransportHolder& Holder : Holders)
	{
		SetHolderLoad(*Holder.Avatar, 0.0f);
	}
}

void UKzTransportableComponent::ResetHeightOffsets()
{
	const double ObjectZ = bLifted ? BaseZ : GetOwner()->GetActorLocation().Z;
	for (FKzTransportHolder& Holder : Holders)
	{
		Holder.HeightOffset = ObjectZ - Holder.Avatar->GetActorLocation().Z;
	}
}

float UKzTransportableComponent::GetHolderLoad(const AActor* Holder) const
{
	// Shared by strength: the stronger bears more
	const float Strength = GetTotalStrength();
	const bool bHolds = Holder && Holders.ContainsByPredicate([Holder](const FKzTransportHolder& Each) { return Each.Avatar == Holder; });
	return bLifted && bHolds && Strength > 0.0f ? Mass * GetHolderStrength(*Holder) / Strength : 0.0f;
}

float UKzTransportableComponent::GetHolderStrength(const AActor& Holder) const
{
	// What its legs do: the force its movement accelerates its own mass with, in kilograms
	const APawn* Pawn = Cast<APawn>(&Holder);
	const UCharacterMovementComponent* Movement = Pawn ? Cast<UCharacterMovementComponent>(Pawn->GetMovementComponent()) : nullptr;
	const float Gravity = FMath::Abs(GetWorld()->GetGravityZ());
	return Movement && Gravity > 0.0f ? Movement->Mass * Movement->GetMaxAcceleration() / Gravity : 0.0f;
}

float UKzTransportableComponent::GetTotalStrength() const
{
	float Strength = 0.0f;
	for (const FKzTransportHolder& Holder : Holders)
	{
		Strength += GetHolderStrength(*Holder.Avatar);
	}
	return Strength;
}

FVector UKzTransportableComponent::GetSpot(const FKzTransportHolder& Holder) const
{
	return GetOwner()->GetActorLocation() + GetYawQuat().RotateVector(Holder.LocalSpot);
}

void UKzTransportableComponent::GetHolderShapes(TArray<FKzGroupSweepShape, TInlineAllocator<5>>& OutShapes, FCollisionQueryParams& Params) const
{
	for (const FKzTransportHolder& Holder : Holders)
	{
		Params.AddIgnoredActor(Holder.Avatar);
		if (const APawn* Pawn = Cast<APawn>(Holder.Avatar))
		{
			OutShapes.Add(FKzGroupSweepShape::FromPawn(*Pawn));
		}
	}
}

bool UKzTransportableComponent::ShouldKeepInteractionAlive_Implementation(const FKzInteraction& Interaction, EKzInteractionEndReason& OutReason)
{
	const AActor* Avatar = Interaction.Instigator.Get();
	const FKzTransportHolder* Holder = Avatar ? Holders.FindByPredicate([Avatar](const FKzTransportHolder& Each) { return Each.Avatar.Get() == Avatar; }) : nullptr;
	if (!Holder)
	{
		return true;
	}

	// Holders are led to their spot, but geometry can still hold one back: past this they would be holding something out of reach
	if (FVector::Dist2D(Avatar->GetActorLocation(), GetSpot(*Holder)) > BreakDistance)
	{
		OutReason = EKzInteractionEndReason::OutOfRange;
		return false;
	}

	// A dragged object that drops away, down a hole or off a ledge, leaves its holders behind
	const double HeightGap = GetOwner()->GetActorLocation().Z - Avatar->GetActorLocation().Z - Holder->HeightOffset;
	if (!bLifted && FMath::Abs(HeightGap) > BreakDistance)
	{
		OutReason = EKzInteractionEndReason::OutOfRange;
		return false;
	}

	return true;
}

void UKzTransportableComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!MovedPrimitive || DeltaTime <= 0.0f)
	{
		return;
	}

	// TObjectPtr keeps pointing at a destroyed actor until GC runs, so a null check alone never catches them
	if (Holders.ContainsByPredicate([](const FKzTransportHolder& Holder) { return !IsValid(Holder.Avatar); }))
	{
		RemoveHolder(nullptr);
	}

	if (Holders.IsEmpty())
	{
		return;
	}

	// Strength can change while they hold it, as with what else they carry
	UpdateLift();

	if (bLifted)
	{
		TickLifted(DeltaTime);
	}
	else
	{
		TickDragged(DeltaTime);
	}
}

UKzTransportableComponent::FHolderFit UKzTransportableComponent::FitHolders() const
{
	FHolderFit Fit;
	const int32 NumHolders = Holders.Num();

	TArray<FVector, TInlineAllocator<4>> Intents;
	FVector MeanIntent = FVector::ZeroVector;
	int32 NumIdle = 0;
	FVector IdleSpot = FVector::ZeroVector;
	double MaxSpeed = TNumericLimits<double>::Max();
	for (const FKzTransportHolder& Holder : Holders)
	{
		Fit.Spots.Add(GetSpot(Holder));
		Fit.Centroid += Fit.Spots.Last();

		Intents.Add(Holder.Capture->GetIntent());
		MeanIntent += Intents.Last();
		if (Intents.Last().IsNearlyZero())
		{
			IdleSpot = Fit.Spots.Last();
			++NumIdle;
		}

		// The group is as fast as its slowest member
		const APawn* Pawn = Cast<APawn>(Holder.Avatar);
		if (const UPawnMovementComponent* Movement = Pawn ? Pawn->GetMovementComponent() : nullptr)
		{
			MaxSpeed = FMath::Min(MaxSpeed, static_cast<double>(Movement->GetMaxSpeed()));
		}
	}
	Fit.Centroid /= NumHolders;
	Fit.Pivot = Fit.Centroid;
	Fit.MaxSpeed = MaxSpeed < TNumericLimits<double>::Max() ? MaxSpeed : 0.0;
	MeanIntent /= NumHolders;

	// Idle holders are not dragged: a single one becomes the pivot of a turning object, and IdleHolderScale scales the rest
	const double IdleScale = NumIdle > 0 ? IdleHolderScale : 1.0;

	FVector LocalIntent = GetYawQuat().UnrotateVector(MeanIntent);
	const EKzAxis2D AxesFlags = static_cast<EKzAxis2D>(AllowedAxes);
	if (!EnumHasAnyFlags(AxesFlags, EKzAxis2D::X)) LocalIntent.X = 0.0;
	if (!EnumHasAnyFlags(AxesFlags, EKzAxis2D::Y)) LocalIntent.Y = 0.0;
	LocalIntent.Z = 0.0;
	Fit.Direction = GetYawQuat().RotateVector(LocalIntent) * IdleScale;

	// A lone holder carries a lifted object in front of them: it swings about them to point where they go, the way they face it.
	// Only free to move both ways: along one axis, the direction turns with the object and it could never point there
	const bool bFreeAxes = EnumHasAllFlags(AxesFlags, EKzAxis2D::X | EKzAxis2D::Y);
	if (bRotates && bFreeAxes && NumHolders == 1 && bLifted && !Fit.Direction.IsNearlyZero())
	{
		Fit.Pivot = Fit.Spots[0];
		Fit.HeadingError = FMath::FindDeltaAngleDegrees(Yaw + Holders[0].LocalFacing, Fit.Direction.Rotation().Yaw);
	}

	// The rigid move that best fits every holder's push at their spot: agreeing pushes carry it and opposed ones turn it
	if (bRotates && NumHolders > 1)
	{
		// Turning about a lone idle holder leaves them where they are, whatever the rest push
		const bool bPivotOnIdle = NumIdle == 1;
		Fit.Pivot = bPivotOnIdle ? IdleSpot : Fit.Centroid;

		double Torque = 0.0;
		double Inertia = 0.0;
		for (int32 Index = 0; Index < NumHolders; ++Index)
		{
			const FVector Arm = Fit.Spots[Index] - Fit.Pivot;
			Torque += (Arm ^ Intents[Index]).Z;
			Inertia += Arm.SizeSquared2D();
		}

		if (Inertia > UE_KINDA_SMALL_NUMBER)
		{
			Fit.TurnRate = FMath::RadiansToDegrees(Torque / Inertia) * (bPivotOnIdle ? 1.0 : IdleScale);
		}
	}

	return Fit;
}

void UKzTransportableComponent::TickLifted(float DeltaTime)
{
	AActor* Owner = GetOwner();
	const FVector Location = Owner->GetActorLocation();
	const int32 NumHolders = Holders.Num();
	const FHolderFit Fit = FitHolders();
	const double Strength = GetTotalStrength();

	FVector Delta = FVector::ZeroVector;
	double Turn = 0.0;
	double SwingScale = 1.0;
	if (Fit.MaxSpeed > 0.0 && Strength > 0.0)
	{
		// The closer it is to all they can lift, the slower they go
		double Speed = Fit.MaxSpeed * FMath::Max(0.0, 1.0 - CarrySlowdown * Mass / Strength);

		// Slowed by the mass it shoved last frame, against the strength of everyone holding it
		if (PushedMass > 0.0f)
		{
			Speed *= Strength / (Strength + PushedMass);
		}

		if (Fit.HeadingError != 0.0)
		{
			// A lone holder swings it round before walking off with it, so it never backs into them
			const double MaxTurn = MaxTurnRate * DeltaTime;
			Turn = FMath::Clamp(Fit.HeadingError, -MaxTurn, MaxTurn);
			SwingScale = FMath::Max(0.0, FMath::Cos(FMath::DegreesToRadians(Fit.HeadingError)));
		}
		else
		{
			Turn = FMath::Clamp(Speed * Fit.TurnRate, -MaxTurnRate, MaxTurnRate) * DeltaTime;
		}

		Delta = Fit.Direction * Speed * DeltaTime;
	}

	// The object and its holders move as one body, so a gap the object fits through but a holder does not stops it too.
	// Bodies that simulate physics are pushed instead: the move below is not a teleport, so the physics engine shoves them
	FVector NewLocation = Location;
	PushedMass = 0.0f;
	if (!Delta.IsNearlyZero() || Turn != 0.0)
	{
		TArray<UPrimitiveComponent*> Pushed;
		TArray<FKzGroupSweepShape, TInlineAllocator<5>> Shapes;
		Shapes.Add(FKzGroupSweepShape::FromPrimitive(*MovedPrimitive));

		FCollisionQueryParams Params(SCENE_QUERY_STAT(KzTransportableCarry), false, Owner);
		GetHolderShapes(Shapes, Params);

		if (Turn != 0.0)
		{
			const double WantedTurn = Turn;
			Turn = KzGroupSweep::RotateYaw(*GetWorld(), Shapes, Fit.Pivot, Turn, Params, &Pushed);
			NewLocation = Fit.Pivot + FQuat(FVector::UpVector, FMath::DegreesToRadians(Turn)).RotateVector(Location - Fit.Pivot);
			Yaw = FRotator::NormalizeAxis(Yaw + Turn);

			// A swing a wall blocks would leave a lone holder stuck facing it: they walk off with it as it points instead
			if (FMath::Abs(Turn) < 0.5 * FMath::Abs(WantedTurn))
			{
				SwingScale = 1.0;
			}
		}

		NewLocation += KzGroupSweep::SlideHorizontal(*GetWorld(), Shapes, Delta * SwingScale, Params, &Pushed);

		for (const UPrimitiveComponent* Body : Pushed)
		{
			PushedMass += Body->GetMass();
		}
	}

	// It follows its holders up and down stairs and ramps
	double HolderZ = 0.0;
	for (const FKzTransportHolder& Holder : Holders)
	{
		HolderZ += Holder.Avatar->GetActorLocation().Z + Holder.HeightOffset;
	}
	BaseZ = HolderZ / NumHolders;

	Tilt = FMath::QInterpTo(Tilt, FQuat::Identity, DeltaTime, PoseInterpSpeed);
	Owner->SetActorLocationAndRotation(FVector(NewLocation.X, NewLocation.Y, Location.Z), Tilt * GetYawQuat());

	// Up to their hands, at the height each holds it by. Swept, so it stops under a low ceiling or on a step instead of sinking into it
	double HandsZ = 0.0;
	for (const FKzTransportHolder& Holder : Holders)
	{
		HandsZ += GetHandsZ(Holder) - Holder.GripHeight;
	}
	HandsZ /= NumHolders;

	const double Rise = FMath::FInterpTo(Location.Z, HandsZ, DeltaTime, PoseInterpSpeed) - Location.Z;
	if (!FMath::IsNearlyZero(Rise, 0.01))
	{
		Owner->SetActorLocation(Owner->GetActorLocation() + FVector(0.0, 0.0, Rise), true);
	}

	// Coming to a lone holder's hands, it moves over on its own, swept, and their spot on it moves back by as much, so they stay put
	if (HandsSpot && NumHolders == 1)
	{
		FKzTransportHolder& Holder = Holders[0];
		const FVector Start = Owner->GetActorLocation();
		const FVector Left = GetYawQuat().RotateVector(Holder.LocalSpot - *HandsSpot);
		Owner->SetActorLocation(Start + Left * (PoseInterpSpeed > 0.0f ? FMath::Clamp(DeltaTime * PoseInterpSpeed, 0.0f, 1.0f) : 1.0f), true);

		FVector Moved = GetYawQuat().UnrotateVector(Owner->GetActorLocation() - Start);
		Moved.Z = 0.0;
		Holder.LocalSpot -= Moved;
		if (Holder.LocalSpot.Equals(*HandsSpot, 1.0))
		{
			Holder.LocalSpot = *HandsSpot;
			HandsSpot.Reset();
		}
	}

	// Its velocity, which it keeps when let go
	MovedPrimitive->ComponentVelocity = (Owner->GetActorLocation() - Location) / DeltaTime;

	// Each holder keeps up with how far their spot went this frame
	TArray<FVector, TInlineAllocator<4>> SpotVelocities;
	for (int32 Index = 0; Index < NumHolders; ++Index)
	{
		SpotVelocities.Add((GetSpot(Holders[Index]) - Fit.Spots[Index]) / DeltaTime);
	}
	SteerHolders(SpotVelocities, DeltaTime);

	for (const FKzTransportHolder& Holder : Holders)
	{
		SetHolderLoad(*Holder.Avatar, Strength > 0.0 ? Mass * GetHolderStrength(*Holder.Avatar) / Strength : 0.0f);
	}
}

void UKzTransportableComponent::TickDragged(float DeltaTime)
{
	// Physics moves it, so its heading is wherever that left it
	Yaw = FKzMath::GetUprightYaw(GetOwner()->GetActorQuat());
	const FHolderFit Fit = FitHolders();

	const double BodyMass = MovedPrimitive->GetMass();
	const FVector Velocity = MovedPrimitive->GetPhysicsLinearVelocity();
	const FVector Center = MovedPrimitive->GetCenterOfMass();
	const double Strength = GetTotalStrength() * FMath::Abs(GetWorld()->GetGravityZ());

	// What it did not keep of the last push is what holds it back, friction mostly, or what it runs into. Over the step that push went
	// into, which ran with the last frame's time. Fades while nobody pushes
	const double Follow = 1.0 - FMath::Exp(-DeltaTime / ResistanceSmoothTime);
	double Resisted = 0.0;
	if (!LastImpulse.IsNearlyZero() && LastDeltaTime > 0.0f)
	{
		const FVector Kept = BodyMass * (Velocity - LastVelocity);
		Resisted = FMath::Max(0.0, (LastImpulse - Kept) | LastImpulse.GetSafeNormal()) / LastDeltaTime;
	}
	Resistance = FMath::Lerp(Resistance, Resisted, Follow);

	FVector Target = FVector::ZeroVector;
	double TurnRate = 0.0;
	if (Fit.MaxSpeed > 0.0 && Strength > 0.0)
	{
		// The harder it is to move, the slower it goes, and one too heavy for all of them does not move
		const double Speed = Fit.MaxSpeed * FMath::Max(0.0, 1.0 - Resistance / Strength);
		Target = Fit.Direction * Speed;
		TurnRate = FMath::Clamp(Speed * Fit.TurnRate, -MaxTurnRate, MaxTurnRate);

		// It asks for no more than every holder can follow, so a gap it fits through but a holder does not stops it too
		TArray<UPrimitiveComponent*> Pushed;
		TArray<FKzGroupSweepShape, TInlineAllocator<5>> Shapes;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(KzTransportableDrag), false, GetOwner());
		GetHolderShapes(Shapes, Params);
		if (!Shapes.IsEmpty())
		{
			if (TurnRate != 0.0)
			{
				TurnRate = KzGroupSweep::RotateYaw(*GetWorld(), Shapes, Fit.Pivot, TurnRate * DeltaTime, Params, &Pushed) / DeltaTime;
			}
			if (!Target.IsNearlyZero())
			{
				Target = KzGroupSweep::SlideHorizontal(*GetWorld(), Shapes, Target * DeltaTime, Params, &Pushed) / DeltaTime;
			}
		}

		// Turning about the pivot carries its centre of mass around it
		Target += FVector(0.0, 0.0, FMath::DegreesToRadians(TurnRate)) ^ (Center - Fit.Pivot);
		Target.Z = 0.0;
	}

	// Pushed towards that as hard as its holders are strong; the floor's friction and whatever it runs into do the rest
	const FVector Impulse = (BodyMass * (Target - FVector(Velocity.X, Velocity.Y, 0.0))).GetClampedToMaxSize(Strength * DeltaTime);
	MovedPrimitive->AddImpulse(Impulse);
	LastImpulse = Impulse;
	LastVelocity = Velocity;
	LastDeltaTime = DeltaTime;

	// And turned as hard as they are strong at their arms' length, which also keeps one that must not turn straight
	double Arm = 0.0;
	for (const FVector& Spot : Fit.Spots)
	{
		Arm += FVector::Dist2D(Spot, Center) / Fit.Spots.Num();
	}
	const double MaxAngularImpulse = Strength * Arm * DeltaTime;
	const double Spin = MovedPrimitive->GetPhysicsAngularVelocityInRadians().Z;
	const double AngularImpulse = MovedPrimitive->GetInertiaTensor().Z * (FMath::DegreesToRadians(TurnRate) - Spin);
	MovedPrimitive->AddAngularImpulseInRadians(FVector(0.0, 0.0, FMath::Clamp(AngularImpulse, -MaxAngularImpulse, MaxAngularImpulse)));

	// Each holder keeps up with their spot as the body carries it
	TArray<FVector, TInlineAllocator<4>> SpotVelocities;
	for (const FVector& Spot : Fit.Spots)
	{
		SpotVelocities.Add(MovedPrimitive->GetPhysicsLinearVelocityAtPoint(Spot));
	}
	SteerHolders(SpotVelocities, DeltaTime);
}

void UKzTransportableComponent::SteerHolders(TConstArrayView<FVector> SpotVelocities, float DeltaTime) const
{
	for (int32 Index = 0; Index < Holders.Num(); ++Index)
	{
		const FKzTransportHolder& Holder = Holders[Index];
		AActor* Avatar = Holder.Avatar;

		const FRotator Current = Avatar->GetActorRotation();
		const float DesiredYaw = Yaw + Holder.LocalFacing;
		const float NewYaw = HolderTurnRate > 0.0f ? FMath::FixedTurn(Current.Yaw, DesiredYaw, HolderTurnRate * DeltaTime) : DesiredYaw;
		Avatar->SetActorRotation(FRotator(Current.Pitch, NewYaw, Current.Roll));

		APawn* Pawn = Cast<APawn>(Avatar);
		const UPawnMovementComponent* Movement = Pawn ? Pawn->GetMovementComponent() : nullptr;
		const float MaxSpeed = Movement ? Movement->GetMaxSpeed() : 0.0f;
		if (MaxSpeed <= 0.0f)
		{
			continue;
		}

		FVector Desired = SpotVelocities[Index] + (GetSpot(Holders[Index]) - Pawn->GetActorLocation()) / FollowTime;
		Desired.Z = 0.0;

		// Forced, as the holder's own input is held by the capture and may be ignored by whatever else holds them
		if (!Desired.IsNearlyZero(1.0))
		{
			Pawn->AddMovementInput(Desired.GetClampedToMaxSize(MaxSpeed) / MaxSpeed, 1.0f, true);
		}
	}
}