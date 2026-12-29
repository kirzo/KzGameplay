// Copyright 2026 kirzo

#include "Characters/KzCharacterMovementComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Abilities/KzAbilitySystemComponent.h"
#include "Animation/KzAnimNotify_Footstep.h"
#include "Characters/KzCharacterTags.h"
#include "Characters/KzMovementProfile.h"
#include "Combat/KzCombatLibrary.h"
#include "Components/KzDatabaseComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Input/KzInputTags.h"

namespace KzCharacterMovement
{
	/** How long the speed from before a window counts, both from its input to the window opening and from it closing to moving again. */
	constexpr float CarryTime = 0.3f;

	constexpr float LeanInterpSpeed = 8.0f;

	/** Only a pawn this much ahead is run into, as a cosine; the rest it brushes past. */
	constexpr double MinPushFacing = 0.5;

	/** A run into pawn is met just short of touching; it is let go this far away if it was never reached. */
	constexpr float PushContactMargin = 10.0f;
}

void UKzCharacterMovementComponent::BeginPlay()
{
	Super::BeginPlay();

	AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (UAbilitySystemComponent* Source = AbilitySystem.Get())
	{
		TagsChangedHandle = Source->RegisterGenericGameplayTagEvent().AddWeakLambda(this, [this](const FGameplayTag, int32) { bProfileDirty = true; });
	}
	if (UpdatedComponent)
	{
		PreviousYaw = MeshYaw = UpdatedComponent->GetComponentRotation().Yaw;
	}
}

void UKzCharacterMovementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	EndPivot();
	if (UAbilitySystemComponent* Source = AbilitySystem.Get())
	{
		Source->RegisterGenericGameplayTagEvent().Remove(TagsChangedHandle);
	}
	for (const TWeakObjectPtr<AActor>& Pawn : PushIgnored)
	{
		SetPushIgnored(Pawn.Get(), false);
	}
	PushIgnored.Reset();

	Super::EndPlay(EndPlayReason);
}

void UKzCharacterMovementComponent::UpdateProfile()
{
	if (!bProfileDirty)
	{
		return;
	}
	bProfileDirty = false;

	const UKzDatabaseComponent* Database = GetOwner() ? GetOwner()->FindComponentByClass<UKzDatabaseComponent>() : nullptr;
	const FKzDatabaseItem* Item = Database ? Database->ResolveItem(FKzTypeDef(EPropertyBagPropertyType::SoftObject, UKzMovementProfile::StaticClass()), FKzDatabaseQuery()) : nullptr;
	const FSoftObjectPtr* Answer = Item ? static_cast<const FSoftObjectPtr*>(Item->Value.GetData()) : nullptr;
	const UKzMovementProfile* Found = Answer ? Cast<UKzMovementProfile>(Answer->LoadSynchronous()) : nullptr;
	Profile = Found ? Found : DefaultProfile.Get();
}

void UKzCharacterMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	UpdateProfile();
	SinceDriven += DeltaTime;
	CarryLeft -= DeltaTime;

	const bool bWasFalling = IsFalling();
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	UKzAbilitySystemComponent* KzAbilitySystem = Cast<UKzAbilitySystemComponent>(AbilitySystem.Get());
	if (JumpBufferTime > 0.0f && bWasFalling && IsMovingOnGround() && KzAbilitySystem)
	{
		KzAbilitySystem->ReplayKeptInput(JumpBufferTime, KzTags::Input::Jump);
	}

	UpdatePushed();
	UpdateMesh(DeltaTime);
}

void UKzCharacterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);

	if (IsMovingOnGround())
	{
		CoyoteLeft = 0.0f;
	}
	else
	{
		EndPivot();
	}
}

void UKzCharacterMovementComponent::HandleWalkingOffLedge(const FVector& PreviousFloorImpactNormal, const FVector& PreviousFloorContactNormal, const FVector& PreviousLocation, float TimeDelta)
{
	Super::HandleWalkingOffLedge(PreviousFloorImpactNormal, PreviousFloorContactNormal, PreviousLocation, TimeDelta);
	CoyoteLeft = CoyoteTime;
}

void UKzCharacterMovementComponent::UpdateCharacterStateAfterMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateAfterMovement(DeltaSeconds);

	// By move rather than by tick, so the server counts the same as the client
	CoyoteLeft -= DeltaSeconds;
}

bool UKzCharacterMovementComponent::TurnsToMovement() const
{
	return bOrientRotationToMovement && RotationRate.Yaw > 0.0;
}

FVector UKzCharacterMovementComponent::GetHeading(const FVector& Input, float& OutDrive) const
{
	OutDrive = 1.0f;
	if (!Profile || !TurnsToMovement())
	{
		return Input;
	}

	const FVector Forward = UpdatedComponent->GetForwardVector().GetSafeNormal2D();
	OutDrive = FMath::Lerp(1.0f, FMath::Max(static_cast<float>(Forward | Input), 0.0f), Profile->FollowFacing);
	const FVector Heading = FMath::Lerp(Input, Forward, Profile->FollowFacing).GetSafeNormal2D();
	return Heading.IsNearlyZero() ? Forward : Heading;
}

void UKzCharacterMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	if (PushVelocity.IsSet())
	{
		Velocity = PushVelocity.GetValue();
		PushVelocity.Reset();
	}

	const bool bDriven = !Acceleration.IsNearlyZero();
	if (HeldSpeed > 0.0f && !bDriven && !HasAnimRootMotion())
	{
		const FVector Held = UpdatedComponent->GetForwardVector().GetSafeNormal2D() * HeldSpeed;
		Velocity = FVector(Held.X, Held.Y, Velocity.Z);
		return;
	}

	const bool bProfiled = Profile && IsMovingOnGround() && !bFluid && !bHasRequestedVelocity && !HasAnimRootMotion() && DeltaTime >= MIN_TICK_TIME
		&& CharacterOwner && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy;
	if (!bProfiled)
	{
		EndPivot();
		TakeCarriedSpeed();
		Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
	}
	else if (!UpdatePivot(DeltaTime))
	{
		TakeCarriedSpeed();
		CalcGroundVelocity(DeltaTime, BrakingDeceleration);
		if (bUseRVOAvoidance)
		{
			CalcAvoidanceVelocity(DeltaTime);
		}
	}

	if (bDriven && OpenWindows == 0 && IsMovingOnGround())
	{
		DrivenVelocity = Velocity;
		SinceDriven = 0.0f;
	}
}

void UKzCharacterMovementComponent::CalcGroundVelocity(float DeltaTime, float BrakingDeceleration)
{
	const FVector Input = Acceleration.GetSafeNormal2D();
	FVector Direction = Velocity.GetSafeNormal2D();
	float Speed = Velocity.Size2D();

	// Steer
	float Drive = 0.0f;
	if (!Input.IsNearlyZero() && !(Profile->bCoast && !TurnsToMovement()))
	{
		const FVector Heading = GetHeading(Input, Drive);
		const FVector Steered = FMath::Lerp(Direction * Speed, Heading * Speed, FMath::Min(DeltaTime * Profile->Grip, 1.0f));
		Speed = Steered.Size2D();
		Direction = Speed > UE_KINDA_SMALL_NUMBER ? Steered.GetSafeNormal2D() : Heading;
	}

	const float Brake = UKzMovementProfile::Evaluate(Profile->Braking, Speed, BrakingDeceleration) * DeltaTime;
	if (Profile->bCoast)
	{
		// The ground falls away along the movement where its normal leans with it
		const double Fall = CurrentFloor.bBlockingHit ? CurrentFloor.HitResult.ImpactNormal | Direction : 0.0;
		Speed += static_cast<float>(-GetGravityZ() * Fall) * Profile->SlopePush * DeltaTime - Brake;
	}
	else if (Input.IsNearlyZero())
	{
		Speed -= Brake;
	}
	else
	{
		const float MaxSpeedNow = FMath::Max(GetMaxSpeed() * AnalogInputModifier, GetMinAnalogSpeed());
		Speed = Speed > MaxSpeedNow
			? FMath::Max(Speed - Brake, MaxSpeedNow)
			: FMath::Min(Speed + UKzMovementProfile::Evaluate(Profile->Acceleration, Speed, GetMaxAcceleration()) * Drive * DeltaTime, MaxSpeedNow);
	}

	Velocity = Direction * FMath::Max(Speed, 0.0f);
}

bool UKzCharacterMovementComponent::UpdatePivot(float DeltaTime)
{
	const FVector Input = Acceleration.GetSafeNormal2D();
	const bool bCanPivot = Profile->bPivot && !Profile->bCoast && !Input.IsNearlyZero() && TurnsToMovement();
	if (!bPivoting)
	{
		if (!bCanPivot || Velocity.SizeSquared2D() < FMath::Square(Profile->PivotMinSpeed)
			|| (Velocity.GetSafeNormal2D() | Input) > FMath::Cos(FMath::DegreesToRadians(Profile->PivotAngle)))
		{
			return false;
		}

		bPivoting = true;
		PivotElapsed = 0.0f;
		PivotVelocity = FVector(Velocity.X, Velocity.Y, 0.0);
		if (UAbilitySystemComponent* Source = AbilitySystem.Get())
		{
			Source->AddLooseGameplayTag(KzTags::Character::State_Pivoting);
		}
		if (USkeletalMeshComponent* Mesh = CharacterOwner->GetMesh())
		{
			UKzAnimNotify_Footstep::ExecuteCue(*Mesh, Profile->PivotCue, GetActorFeetLocation());
		}
	}
	else if (!bCanPivot || (PivotVelocity | Input) > 0.0)
	{
		// Let go, taken over by an action, or pressed the way it went again
		EndPivot();
		return false;
	}

	PivotElapsed += DeltaTime;
	const float Left = 1.0f - PivotElapsed / Profile->PivotDuration;
	if (Left > 0.0f)
	{
		Velocity = PivotVelocity * Left;
	}
	else
	{
		Velocity = Input * (PivotVelocity.Size2D() * Profile->PivotExitSpeed);
		EndPivot();
	}
	return true;
}

void UKzCharacterMovementComponent::EndPivot()
{
	if (bPivoting)
	{
		bPivoting = false;
		if (UAbilitySystemComponent* Source = AbilitySystem.Get())
		{
			Source->RemoveLooseGameplayTag(KzTags::Character::State_Pivoting);
		}
	}
}

void UKzCharacterMovementComponent::PhysicsRotation(float DeltaTime)
{
	// A pivot turns evenly over what is left of it, so it leaves facing the way out
	if (bPivoting && Profile)
	{
		const double Left = FMath::Abs(FMath::FindDeltaAngleDegrees(UpdatedComponent->GetComponentRotation().Yaw, Acceleration.Rotation().Yaw));
		const TGuardValue<double> PivotRate(RotationRate.Yaw, Left / FMath::Max(Profile->PivotDuration - PivotElapsed, DeltaTime));
		Super::PhysicsRotation(DeltaTime);
		return;
	}
	Super::PhysicsRotation(DeltaTime);
}

void UKzCharacterMovementComponent::OpenWindow(float SpeedIn)
{
	const FVector Came = SinceDriven <= KzCharacterMovement::CarryTime ? DrivenVelocity : Velocity;
	if (OpenWindows++ == 0)
	{
		// One action after another keeps what the first came with
		EntrySpeed = FMath::Max(static_cast<float>(Came.Size2D()), CarryLeft > 0.0f ? CarriedSpeed : 0.0f);
		HeldSpeed = 0.0f;
	}
	HeldSpeed = FMath::Max(HeldSpeed, static_cast<float>(Came | UpdatedComponent->GetForwardVector().GetSafeNormal2D()) * SpeedIn);
}

void UKzCharacterMovementComponent::CloseWindow(float SpeedOut)
{
	if (OpenWindows == 0 || --OpenWindows > 0)
	{
		return;
	}

	HeldSpeed = 0.0f;
	CarriedSpeed = EntrySpeed * SpeedOut;
	CarryLeft = KzCharacterMovement::CarryTime;
}

void UKzCharacterMovementComponent::TakeCarriedSpeed()
{
	const FVector Input = Acceleration.GetSafeNormal2D();
	if (CarryLeft <= 0.0f || Input.IsNearlyZero() || !IsMovingOnGround())
	{
		return;
	}
	CarryLeft = 0.0f;

	float Drive = 1.0f;
	const FVector Heading = GetHeading(Input, Drive);
	const float Speed = FMath::Min(CarriedSpeed, GetMaxSpeed() * AnalogInputModifier) * Drive;
	if (Speed > Velocity.Size2D())
	{
		Velocity = Heading * Speed;
	}
}

void UKzCharacterMovementComponent::HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta)
{
	if (!StartPush(Hit))
	{
		Super::HandleImpact(Hit, TimeSlice, MoveDelta);
	}
}

bool UKzCharacterMovementComponent::StartPush(const FHitResult& Hit)
{
	AActor* Pawn = Cast<APawn>(Hit.GetActor());
	if (!Pawn || !Profile || !Profile->bPushPawnsAside || !IsMovingOnGround() || Velocity.SizeSquared2D() < FMath::Square(Profile->PushMinSpeed)
		|| (Velocity.GetSafeNormal2D() | -Hit.ImpactNormal) < KzCharacterMovement::MinPushFacing)
	{
		return false;
	}

	FKzHitDefense Defense;
	if (UKzCombatLibrary::ResolveHit(GetOwner(), Pawn, FGameplayTagContainer(), 0.0f, Defense) != EKzHitResult::Hit)
	{
		return false;
	}

	SetPushIgnored(Pawn, true);
	PushIgnored.Add(Pawn);
	PushDirection = Velocity;
	PushReaction = Profile->PushReaction;
	PushVelocity = Velocity * (1.0f - Profile->PushSpeedLoss);
	return true;
}

void UKzCharacterMovementComponent::UpdatePushed()
{
	AActor* Owner = GetOwner();
	if (PushIgnored.IsEmpty() || !Owner)
	{
		return;
	}

	UKzCombatLibrary::PushAside(*Owner, PushDirection, PushReaction, Pushed);
	for (auto It = PushIgnored.CreateIterator(); It; ++It)
	{
		AActor* Pawn = It->Get();
		const float Margin = Pushed.Contains(*It) ? 0.0f : KzCharacterMovement::PushContactMargin;
		const float Reach = Pawn ? Owner->GetSimpleCollisionRadius() + Pawn->GetSimpleCollisionRadius() + Margin : 0.0f;
		if (!Pawn || FVector::DistSquaredXY(Owner->GetActorLocation(), Pawn->GetActorLocation()) > FMath::Square(Reach))
		{
			SetPushIgnored(Pawn, false);
			Pushed.Remove(*It);
			It.RemoveCurrent();
		}
	}
}

void UKzCharacterMovementComponent::SetPushIgnored(AActor* Pawn, bool bIgnored) const
{
	UPrimitiveComponent* Body = Pawn ? Cast<UPrimitiveComponent>(Pawn->GetRootComponent()) : nullptr;
	if (Body && UpdatedPrimitive)
	{
		UpdatedPrimitive->IgnoreActorWhenMoving(Pawn, bIgnored);
		Body->IgnoreActorWhenMoving(GetOwner(), bIgnored);
	}
}

float UKzCharacterMovementComponent::GetLean() const
{
	return UpdatedComponent ? static_cast<float>(MeshLean | UpdatedComponent->GetRightVector()) : 0.0f;
}

void UKzCharacterMovementComponent::UpdateMesh(float DeltaTime)
{
	USkeletalMeshComponent* Mesh = CharacterOwner ? CharacterOwner->GetMesh() : nullptr;
	if (!Mesh || !UpdatedComponent || DeltaTime < MIN_TICK_TIME)
	{
		return;
	}

	const FQuat Facing = UpdatedComponent->GetComponentQuat();
	const float Yaw = Facing.Rotator().Yaw;
	TurnRate = FMath::FindDeltaAngleDegrees(PreviousYaw, Yaw) / DeltaTime;
	PreviousYaw = Yaw;

	FVector TargetLean = FVector::ZeroVector;
	if (Profile && Profile->Lean > 0.0f && IsMovingOnGround() && OpenWindows == 0)
	{
		const FVector Pull = (Velocity - PreviousVelocity) / DeltaTime;
		const double Balance = FMath::RadiansToDegrees(FMath::Atan(Pull.Size2D() / 980.0));
		TargetLean = Pull.GetSafeNormal2D() * FMath::Min(Balance * Profile->Lean, static_cast<double>(Profile->MaxLean));
	}
	PreviousVelocity = Velocity;
	Lean = FMath::VInterpTo(Lean, TargetLean, DeltaTime, KzCharacterMovement::LeanInterpSpeed);

	StepElapsed += DeltaTime;
	if (MeshStepRate <= 0.0f || MovementMode == MOVE_None || StepElapsed >= 1.0f / MeshStepRate)
	{
		StepElapsed = 0.0f;
		MeshYaw = Yaw;
		MeshLean = Lean;
	}

	const double LeanAngle = MeshLean.Size();
	const bool bTurned = !FMath::IsNearlyEqual(MeshYaw, Yaw) || LeanAngle > 0.05;
	if (bTurned || bMeshTurned)
	{
		bMeshTurned = bTurned;
		const FQuat Leaned = bTurned && LeanAngle > 0.05 ? FQuat(FVector::UpVector ^ MeshLean.GetSafeNormal(), FMath::DegreesToRadians(LeanAngle)) : FQuat::Identity;
		Mesh->SetRelativeRotation(Facing.Inverse() * Leaned * FQuat(FRotator(0.0, MeshYaw, 0.0)) * CharacterOwner->GetBaseRotationOffset());
	}
}