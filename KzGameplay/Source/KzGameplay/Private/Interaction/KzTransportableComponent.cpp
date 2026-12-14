// Copyright 2026 kirzo

#include "Interaction/KzTransportableComponent.h"
#include "Collision/KzGroupSweep.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "Input/KzInputTags.h"
#include "Input/Modifiers/KzInputModifier_Capture.h"
#include "Interaction/KzInteractableComponent.h"
#include "Interaction/KzInteractionTags.h"
#include "Interaction/KzInteractorComponent.h"

namespace
{
	// How long a holder takes to close the gap to their spot, on top of keeping up with it
	constexpr double FollowTime = 0.1;

	// How long what holds a dragged object back takes to show in its speed, so one frame of contact does not stop it
	constexpr double ResistanceSmoothTime = 0.1;

	// Closer than this to what they grabbed, a holder has no way to face
	constexpr double MinFacingDistance = 5.0;

	// Where a pose's forward points on the floor: unlike the rotator's yaw, it does not flip when the object rolls past 90 degrees
	double GetHeading(const FQuat& Rotation)
	{
		const FVector Forward = Rotation.GetForwardVector();
		return FMath::RadiansToDegrees(FMath::Atan2(Forward.Y, Forward.X));
	}
}

UKzTransportableComponent::UKzTransportableComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;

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
	const FQuat Rotation = Owner->GetActorQuat();
	if (Holders.IsEmpty() || Mode == EKzTransportMode::Drag)
	{
		Yaw = GetHeading(Rotation);
	}

	if (Holders.IsEmpty())
	{
		LastImpulse = FVector::ZeroVector;
		Resistance = 0.0;
		PushedMass = 0.0f;

		if (Mode == EKzTransportMode::Carry)
		{
			// Read while it still simulates. Picked up in the pose it rests in, it eases level from there, and its weight goes to its holders
			Mass = MovedPrimitive->GetMass();
			Tilt = Rotation * GetYawQuat().Inverse();
			MovedPrimitive->ComponentVelocity = FVector::ZeroVector;
			MovedPrimitive->SetSimulatePhysics(false);

			// Where it rests upright on whatever its lowest point touches, as it may lie tipped on its side
			const FBoxSphereBounds Local = MovedPrimitive->CalcLocalBounds();
			BaseZ = MovedPrimitive->Bounds.GetBox().Min.Z - (Local.Origin.Z - Local.BoxExtent.Z) * MovedPrimitive->GetComponentScale().Z;
		}
	}

	// The interaction spot rides on the object, so measured in its own frame it is where the holder stands with the object level,
	// whatever tilt it has right now; without a spot, wherever the holder is
	FKzTransformSource Spot;
	FVector LocalSpot = Interactable && Interactable->GetInteractionSpot(Spot)
		? Owner->GetActorTransform().InverseTransformPositionNoScale(Spot.GetLocation())
		: GetYawQuat().UnrotateVector(Avatar->GetActorLocation() - OwnerLocation);
	LocalSpot.Z = 0.0;

	FKzTransportHolder& Holder = Holders.AddDefaulted_GetRef();
	Holder.Avatar = Avatar;
	Holder.Capture = NewObject<UKzInputModifier_Capture>(this);
	Holder.Interactable = Interactable;
	Holder.LocalSpot = LocalSpot;
	Holder.HeightOffset = (Mode == EKzTransportMode::Carry ? BaseZ : OwnerLocation.Z) - Avatar->GetActorLocation().Z;

	// The holder's input stops moving them and becomes the object's intent instead, and their hands are busy
	Interaction.PushInputModifier(Avatar, KzTags::Input::Move, Holder.Capture);
	Interaction.GrantTag(Avatar, KzTags::Interaction::State_Transporting);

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

	OnHoldersChanged.Broadcast(Holders.Num(), Mode == EKzTransportMode::Carry ? MinHolders : 1);
	SetComponentTickEnabled(true);
}

void UKzTransportableComponent::RemoveHolder(AActor* Avatar)
{
	if (Avatar)
	{
		if (MovedPrimitive)
		{
			MovedPrimitive->IgnoreActorWhenMoving(Avatar, false);
		}

		if (Mode == EKzTransportMode::Carry)
		{
			SetHolderLoad(*Avatar, 0.0f);
		}
	}

	// A cleanup that comes after its holder was already dropped finds nothing, and must not let the object go a second time
	if (Holders.RemoveAll([Avatar](const FKzTransportHolder& Holder) { return Holder.Avatar == Avatar || !IsValid(Holder.Avatar); }) == 0)
	{
		return;
	}

	if (Holders.IsEmpty())
	{
		SetComponentTickEnabled(false);

		// Let go, it is a body again: it keeps the speed it was carried at and falls, its low centre of mass setting it upright
		if (Mode == EKzTransportMode::Carry && IsValid(MovedPrimitive))
		{
			MovedPrimitive->SetSimulatePhysics(true);
			MovedPrimitive->SetPhysicsLinearVelocity(MovedPrimitive->ComponentVelocity);
		}
	}

	OnHoldersChanged.Broadcast(Holders.Num(), Mode == EKzTransportMode::Carry ? MinHolders : 1);
}

bool UKzTransportableComponent::CanMove() const
{
	return Mode == EKzTransportMode::Drag ? !Holders.IsEmpty() : Holders.Num() >= MinHolders;
}

float UKzTransportableComponent::GetHolderLoad() const
{
	// Too few to lift it, the floor bears the share of the hands it lacks
	return Mode == EKzTransportMode::Carry && !Holders.IsEmpty() ? Mass / FMath::Max(Holders.Num(), MinHolders) : 0.0f;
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
	if (Mode == EKzTransportMode::Drag && FMath::Abs(HeightGap) > BreakDistance)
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

	if (Mode == EKzTransportMode::Carry)
	{
		TickCarried(DeltaTime);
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

void UKzTransportableComponent::TickCarried(float DeltaTime)
{
	AActor* Owner = GetOwner();
	const FVector Location = Owner->GetActorLocation();
	const int32 NumHolders = Holders.Num();
	const FHolderFit Fit = FitHolders();

	FVector Delta = FVector::ZeroVector;
	double Turn = 0.0;
	if (CanMove() && Fit.MaxSpeed > 0.0)
	{
		const float Alpha = FullSpeedHolders > 1 ? FMath::Clamp(static_cast<float>(NumHolders - 1) / (FullSpeedHolders - 1), 0.0f, 1.0f) : 1.0f;
		double Speed = Fit.MaxSpeed * FMath::Lerp(SpeedScale, FullSpeedScale, Alpha);

		// Slowed by the mass it shoved last frame, against the strength of everyone holding it
		if (PushedMass > 0.0f)
		{
			const double Strength = GetTotalStrength();
			Speed *= Strength / (Strength + PushedMass);
		}

		Delta = Fit.Direction * Speed * DeltaTime;
		Turn = FMath::Clamp(Speed * Fit.TurnRate, -MaxTurnRate, MaxTurnRate) * DeltaTime;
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
			Turn = KzGroupSweep::RotateYaw(*GetWorld(), Shapes, Fit.Pivot, Turn, Params, &Pushed);
			NewLocation = Fit.Pivot + FQuat(FVector::UpVector, FMath::DegreesToRadians(Turn)).RotateVector(Location - Fit.Pivot);
			Yaw = FRotator::NormalizeAxis(Yaw + Turn);
		}

		NewLocation += KzGroupSweep::SlideHorizontal(*GetWorld(), Shapes, Delta, Params, &Pushed);

		for (const UPrimitiveComponent* Body : Pushed)
		{
			PushedMass += Body->GetMass();
		}
	}

	// Enough hands lift it level; too few raise the end they hold, the far one still on the floor
	FQuat TargetTilt = FQuat::Identity;
	double TargetLift = LiftHeight;
	if (!CanMove())
	{
		TargetLift = 0.0;

		const FVector ToHolders = (Fit.Centroid - Location).GetSafeNormal2D();
		if (TiltAngle > 0.0f && !ToHolders.IsZero())
		{
			const double Angle = FMath::DegreesToRadians(TiltAngle);
			const FVector Extent = MovedPrimitive->CalcLocalBounds().BoxExtent * MovedPrimitive->GetComponentScale().GetAbs();
			const FVector LocalDir = GetYawQuat().UnrotateVector(ToHolders);
			const double HalfLength = FMath::Abs(LocalDir.X) * Extent.X + FMath::Abs(LocalDir.Y) * Extent.Y;

			TargetTilt = FQuat(FVector::CrossProduct(ToHolders, FVector::UpVector), Angle);
			TargetLift = HalfLength * FMath::Sin(Angle) + Extent.Z * (FMath::Cos(Angle) - 1.0);
		}
	}

	// It follows its holders up and down stairs and ramps
	double HolderZ = 0.0;
	for (const FKzTransportHolder& Holder : Holders)
	{
		HolderZ += Holder.Avatar->GetActorLocation().Z + Holder.HeightOffset;
	}
	BaseZ = HolderZ / NumHolders;

	Tilt = FMath::QInterpTo(Tilt, TargetTilt, DeltaTime, PoseInterpSpeed);
	Owner->SetActorLocationAndRotation(FVector(NewLocation.X, NewLocation.Y, Location.Z), Tilt * GetYawQuat());

	// Swept, so it stops under a low ceiling or on a step instead of sinking into it
	const double Rise = FMath::FInterpTo(Location.Z, BaseZ + TargetLift, DeltaTime, PoseInterpSpeed) - Location.Z;
	if (!FMath::IsNearlyZero(Rise, 0.01))
	{
		Owner->SetActorLocation(Owner->GetActorLocation() + FVector(0.0, 0.0, Rise), true);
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

	const float Load = GetHolderLoad();
	for (const FKzTransportHolder& Holder : Holders)
	{
		SetHolderLoad(*Holder.Avatar, Load);
	}
}

void UKzTransportableComponent::TickDragged(float DeltaTime)
{
	// Physics moves it, so its heading is wherever that left it
	Yaw = GetHeading(GetOwner()->GetActorQuat());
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

		// What they grabbed, not the object's centre, which may not line up with it. Standing on it, they keep their heading
		const FVector ToInteractable = Holder.Interactable ? (Holder.Interactable->GetComponentLocation() - Avatar->GetActorLocation()) * FVector(1.0, 1.0, 0.0) : FVector::ZeroVector;
		if (ToInteractable.SizeSquared() > FMath::Square(MinFacingDistance))
		{
			const FRotator Current = Avatar->GetActorRotation();
			const float Desired = ToInteractable.Rotation().Yaw;
			const float NewYaw = HolderTurnRate > 0.0f ? FMath::FixedTurn(Current.Yaw, Desired, HolderTurnRate * DeltaTime) : Desired;
			Avatar->SetActorRotation(FRotator(Current.Pitch, NewYaw, Current.Roll));
		}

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