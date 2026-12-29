// Copyright 2026 kirzo

#include "Abilities/KzGameplayAbility_Jump.h"
#include "Input/KzInputTags.h"
#include "Interaction/KzInteractionTags.h"
#include "GameFramework/Character.h"

UKzGameplayAbility_Jump::UKzGameplayAbility_Jump()
{
	// The character movement predicts the jump on its own; the server jumps too as it hears the activation
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;

	FKzAbilityInput Binding;
	Binding.InputTag = KzTags::Input::Jump;
	Binding.Policy = EKzAbilityInputPolicy::ActivateAndListen;
	InputBindings.Add(Binding);

	// Hands on something it carries or drags
	ActivationBlockedTags.AddTag(KzTags::Interaction::State_Transporting);
}

bool UKzGameplayAbility_Jump::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const ACharacter* Character = ActorInfo ? Cast<ACharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags) && Character && Character->CanJump();
}

void UKzGameplayAbility_Jump::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	if (!Character || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	Character->Jump();

	// Let go before a landing or a Cancel Window replayed the press: no release is coming
	const bool bHeld = InputBindings.ContainsByPredicate([this](const FKzAbilityInput& Binding) { return IsInputPressed(Binding.InputTag); });
	if (!bHeld && IsLocallyControlled())
	{
		EndOnceJumped();
	}
}

void UKzGameplayAbility_Jump::InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo)
{
	Super::InputReleased(Handle, ActorInfo, ActivationInfo);
	EndOnceJumped();
}

void UKzGameplayAbility_Jump::EndOnceJumped()
{
	ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	if (Character && Character->bPressedJump && !Character->bWasJumping)
	{
		Character->OnCharacterMovementUpdated.AddUniqueDynamic(this, &ThisClass::HandleMovementUpdated);
		return;
	}
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UKzGameplayAbility_Jump::HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity)
{
	// A server correction replays moves from before the jump
	const ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo());
	if (!Character || !Character->bClientUpdating)
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UKzGameplayAbility_Jump::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// However it ends, cancelled too: a jump left held would go on rising for the rest of Jump Max Hold Time
	if (ACharacter* Character = Cast<ACharacter>(GetAvatarActorFromActorInfo()))
	{
		Character->OnCharacterMovementUpdated.RemoveDynamic(this, &ThisClass::HandleMovementUpdated);
		Character->StopJumping();
	}

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}