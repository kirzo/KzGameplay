// Copyright 2026 kirzo

#include "Abilities/Tasks/AbilityTask_MoveToLocationUsingInput.h"
#include "Animation/KzAnimationSource.h"
#include "Combat/KzCombatTags.h"
#include "Input/KzInputHandlerComponent.h"
#include "Input/KzInputTags.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/MovementComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Net/UnrealNetwork.h"
#include "Engine/World.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AbilityTask_MoveToLocationUsingInput)

namespace KzMoveToLocation
{
	/** Closer than this, an avatar that is not heading for the target steps onto it: if it turned, it would circle it or go past. */
	constexpr float SettleDistance = 50.0f;

	/** How straight it has to head for the target to walk the rest, as a cosine. */
	constexpr double MinHeading = 0.7;

	/** Closer than this it slides there: a whole step would be too much. */
	constexpr float MinStepDistance = 10.0f;

	/** How long it takes without a step animation. */
	constexpr float SlideTime = 0.2f;
}

UAbilityTask_MoveToLocationUsingInput::UAbilityTask_MoveToLocationUsingInput(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bTickingTask = true;
	bSimulatedTask = false;
	bIsFinished = false;
	bIsInterpolatingPhase = false;
}

UAbilityTask_MoveToLocationUsingInput* UAbilityTask_MoveToLocationUsingInput::MoveToLocationUsingInput(
	UGameplayAbility* OwningAbility,
	FName TaskInstanceName,
	FKzTransformSource Target,
	EKzTargetVerticalAlignment VerticalAlignment,
	float AcceptanceRadius,
	float Timeout,
	bool bBlockPlayerInput,
	bool bUseTargetRotation,
	float InterpolationDuration)
{
	UAbilityTask_MoveToLocationUsingInput* MyObj = NewAbilityTask<UAbilityTask_MoveToLocationUsingInput>(OwningAbility, TaskInstanceName);

	MyObj->Target = Target;
	MyObj->VerticalAlignment = VerticalAlignment;
	MyObj->ResolveTarget();

	MyObj->bUseTargetRotation = bUseTargetRotation;
	MyObj->AcceptanceRadius = FMath::Max(AcceptanceRadius, 4.0f);
	MyObj->Timeout = Timeout;
	MyObj->InterpolationDuration = FMath::Max(InterpolationDuration, 0.0f);
	MyObj->bBlockInput = bBlockPlayerInput;

	return MyObj;
}

UKzInputHandlerComponent* UAbilityTask_MoveToLocationUsingInput::GetInputHandler() const
{
	AActor* Avatar = GetAvatarActor();
	return Avatar ? Avatar->FindComponentByClass<UKzInputHandlerComponent>() : nullptr;
}

FName UAbilityTask_MoveToLocationUsingInput::GetBlockSourceID() const
{
	// Unique per task, so two of these running at once cannot release each other's block
	return FName(*FString::Printf(TEXT("MoveToLocation_%u"), GetUniqueID()));
}

void UAbilityTask_MoveToLocationUsingInput::ResolveTarget()
{
	// A target destroyed on the way leaves the last place it was
	if ((Target.SourceType == EKzTransformSourceType::Scene && !IsValid(Target.SourceComponent)) || (Target.SourceType == EKzTransformSourceType::Actor && !IsValid(Target.SourceActor)))
	{
		return;
	}

	const FTransform Resolved = Target.GetTransform();
	TargetLocation = Kz::ResolveVerticalAlignedLocation(GetAvatarActor(), Resolved.GetLocation(), VerticalAlignment);
	TargetRotation = FRotator(0.0f, Resolved.Rotator().Yaw, 0.0f);
}

void UAbilityTask_MoveToLocationUsingInput::Activate()
{
	Super::Activate();
	TimeStarted = GetWorld()->GetTimeSeconds();
	StuckTime = 0.0f;

	if (AActor* Avatar = GetAvatarActor())
	{
		LastLocation = Avatar->GetActorLocation();
	}

	// Safely block player movement input if requested
	if (bBlockInput)
	{
		if (UKzInputHandlerComponent* Handler = GetInputHandler())
		{
			Handler->PushInputIgnore(KzTags::Input::Move, GetBlockSourceID(), true, 0);
		}
	}
}

void UAbilityTask_MoveToLocationUsingInput::TickTask(float DeltaTime)
{
	Super::TickTask(DeltaTime);

	if (bIsFinished) return;

	APawn* AvatarPawn = Cast<APawn>(GetAvatarActor());
	if (!AvatarPawn)
	{
		bIsFinished = true;
		EndTask();
		return;
	}

	const float CurrentTime = GetWorld()->GetTimeSeconds();

	if (bTrackTarget)
	{
		ResolveTarget();
	}

	// Check for Timeout Fallback
	if (Timeout > 0.0f && !bIsInterpolatingPhase && (CurrentTime - TimeStarted) >= Timeout)
	{
		bIsFinished = true;

		AvatarPawn->TeleportTo(TargetLocation, TargetRotation);

		if (ShouldBroadcastAbilityTaskDelegates())
		{
			OnTargetReached.Broadcast(true);
		}
		EndTask();
		return;
	}

	if (!bIsInterpolatingPhase)
	{
		// Calculate Distance to Target (ignoring Z)
		FVector CurrentLocation = AvatarPawn->GetActorLocation();
		FVector DirectionToTarget = TargetLocation - CurrentLocation;
		DirectionToTarget.Z = 0.0f;
		const float DistanceToTargetSq = DirectionToTarget.SizeSquared();

		bool bJustFinished = false;
		bool bSettling = false;

		// Check if reached naturally
		if (DistanceToTargetSq <= FMath::Square(AcceptanceRadius))
		{
			bJustFinished = true;
		}
		else
		{
			const FVector Velocity = AvatarPawn->GetVelocity();
			const FVector Heading = (Velocity.SizeSquared2D() > 1.0 ? Velocity : AvatarPawn->GetActorForwardVector()).GetSafeNormal2D();
			bSettling = DistanceToTargetSq < FMath::Square(KzMoveToLocation::SettleDistance) && (Heading | DirectionToTarget.GetSafeNormal()) < KzMoveToLocation::MinHeading;
		}

		if (bSettling)
		{
			// Where a teleport would leave it, or here if there is no room
			bJustFinished = true;
			bTrackTarget = false;
			if (!GetWorld()->FindTeleportSpot(AvatarPawn, TargetLocation, AvatarPawn->GetActorRotation()))
			{
				TargetLocation = CurrentLocation;
			}
			InterpolationDuration = FMath::Max(InterpolationDuration, PlayStep(*AvatarPawn));
		}
		else if (!bJustFinished)
		{
			// Inject Input
			AvatarPawn->AddMovementInput(DirectionToTarget.GetSafeNormal(), 1.0f, true);

			// Anti-Stuck
			if ((CurrentTime - TimeStarted) > 0.15f && DistanceToTargetSq < FMath::Square(AvatarPawn->GetSimpleCollisionRadius()))
			{
				if (FVector::DistSquaredXY(CurrentLocation, LastLocation) < FMath::Square(1.0f))
				{
					StuckTime += DeltaTime;

					if (StuckTime >= 0.1f)
					{
						bJustFinished = true;
						TargetLocation = CurrentLocation;
						bTrackTarget = false;
					}
				}
				else
				{
					StuckTime = 0.0f;
				}
			}

			LastLocation = CurrentLocation;
		}

		if (bJustFinished)
		{
			if (UMovementComponent* MovementComponent = AvatarPawn->FindComponentByClass< UMovementComponent>())
			{
				MovementComponent->StopMovementImmediately();
			}

			if (bUseTargetRotation || bSettling)
			{
				// Enter interpolation phase
				bIsInterpolatingPhase = true;
				TimeInterpolationStarted = CurrentTime;
				StartLocationForInterpolation = CurrentLocation;
				StartRotationQuat = AvatarPawn->GetActorQuat();
				TargetRotationQuat = bUseTargetRotation ? TargetRotation.Quaternion() : StartRotationQuat;
			}
			else
			{
				// Finish immediately
				bIsFinished = true;
				if (ShouldBroadcastAbilityTaskDelegates()) OnTargetReached.Broadcast(false);
				EndTask();
			}
		}
	}
	else
	{
		if (InterpolationDuration <= 0.0f)
		{
			AvatarPawn->SetActorRotation(TargetRotation);
			bIsFinished = true;
			if (ShouldBroadcastAbilityTaskDelegates()) OnTargetReached.Broadcast(false);
			EndTask();
			return;
		}

		float Alpha = (CurrentTime - TimeInterpolationStarted) / InterpolationDuration;
		Alpha = FMath::Clamp(Alpha, 0.0f, 1.0f);

		FVector NewLocation = FMath::Lerp(StartLocationForInterpolation, TargetLocation, Alpha);
		FQuat NewRotation = FQuat::Slerp(StartRotationQuat, TargetRotationQuat, Alpha);
		AvatarPawn->SetActorLocationAndRotation(NewLocation, NewRotation, false, nullptr, ETeleportType::TeleportPhysics);

		if (Alpha >= 1.0f)
		{
			bIsFinished = true;
			if (ShouldBroadcastAbilityTaskDelegates()) OnTargetReached.Broadcast(false);
			EndTask();
		}
		return;
	}
}

float UAbilityTask_MoveToLocationUsingInput::PlayStep(const APawn& Pawn)
{
	const FVector Way = TargetLocation - Pawn.GetActorLocation();
	const FGameplayAbilityActorInfo* ActorInfo = Ability ? Ability->GetCurrentActorInfo() : nullptr;
	if (StepAnimation && ActorInfo && Way.SizeSquared2D() >= FMath::Square(KzMoveToLocation::MinStepDistance))
	{
		// By how it will face: it turns as it steps
		const FVector Facing = bUseTargetRotation ? TargetRotation.Vector() : Pawn.GetActorForwardVector();
		FKzAnimationContext Context;
		Context.Mesh = ActorInfo->SkeletalMeshComponent.Get();
		Context.User = &Pawn;
		Context.Tags.AddTag((Facing | Way) < 0.0 ? KzTags::Combat::Direction_Back.GetTag() : KzTags::Combat::Direction_Front.GetTag());

		Step = StepAnimation->Play(Context);
		if (Step)
		{
			TArray<FKzAnimationNotifySpan> Notifies;
			return StepAnimation->GetTimeline(Context, Notifies) / FMath::Max(Step->GetPlayRate(), UE_KINDA_SMALL_NUMBER);
		}
	}
	return KzMoveToLocation::SlideTime;
}

void UAbilityTask_MoveToLocationUsingInput::OnDestroy(bool AbilityIsEnding)
{
	if (Step && !bIsFinished)
	{
		Step->Stop(0.2f);
	}

	// Guarantee that input is restored regardless of how the task ends (Timeout, Cancelled, Completed)
	if (bBlockInput)
	{
		if (UKzInputHandlerComponent* Handler = GetInputHandler())
		{
			Handler->RemoveInputIgnore(KzTags::Input::Move, GetBlockSourceID());
		}
	}

	Super::OnDestroy(AbilityIsEnding);
}

void UAbilityTask_MoveToLocationUsingInput::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UAbilityTask_MoveToLocationUsingInput, Target);
	DOREPLIFETIME(UAbilityTask_MoveToLocationUsingInput, VerticalAlignment);
	DOREPLIFETIME(UAbilityTask_MoveToLocationUsingInput, bUseTargetRotation);
	DOREPLIFETIME(UAbilityTask_MoveToLocationUsingInput, AcceptanceRadius);
	DOREPLIFETIME(UAbilityTask_MoveToLocationUsingInput, Timeout);
	DOREPLIFETIME(UAbilityTask_MoveToLocationUsingInput, InterpolationDuration);
	DOREPLIFETIME(UAbilityTask_MoveToLocationUsingInput, bBlockInput);
}