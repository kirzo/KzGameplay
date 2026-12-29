// Copyright 2026 kirzo

#include "Characters/KzCharacterMovementComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Characters/KzMovementProfile.h"
#include "Components/KzDatabaseComponent.h"
#include "GameFramework/Character.h"

void UKzCharacterMovementComponent::BeginPlay()
{
	Super::BeginPlay();

	AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	if (UAbilitySystemComponent* Source = AbilitySystem.Get())
	{
		TagsChangedHandle = Source->RegisterGenericGameplayTagEvent().AddWeakLambda(this, [this](const FGameplayTag, int32) { bProfileDirty = true; });
	}
}

void UKzCharacterMovementComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UAbilitySystemComponent* Source = AbilitySystem.Get())
	{
		Source->RegisterGenericGameplayTagEvent().Remove(TagsChangedHandle);
	}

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

	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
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
	const bool bProfiled = Profile && IsMovingOnGround() && !bFluid && !bHasRequestedVelocity && !HasAnimRootMotion() && DeltaTime >= MIN_TICK_TIME
		&& CharacterOwner && CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy;
	if (!bProfiled)
	{
		Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
	}
	else
	{
		CalcGroundVelocity(DeltaTime, BrakingDeceleration);
		if (bUseRVOAvoidance)
		{
			CalcAvoidanceVelocity(DeltaTime);
		}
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