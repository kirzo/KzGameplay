// Copyright 2026 kirzo

#include "Abilities/KzGameplayAbility_CancelInteraction.h"
#include "AbilitySystemComponent.h"
#include "Interaction/KzInteractionSubsystem.h"
#include "Interaction/KzInteractionTags.h"
#include "Interaction/KzInteractorComponent.h"
#include "GameFramework/Actor.h"

UKzGameplayAbility_CancelInteraction::UKzGameplayAbility_CancelInteraction()
{
	// Like Interact: the walk runs where the input is, and the interactor asks the authority to end the interaction
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;

	FKzAbilityInput Binding;
	Binding.InputTag = KzTags::Interaction::Input_Cancel;
	Binding.Policy = EKzAbilityInputPolicy::ActivateAndListen;
	InputBindings.Add(Binding);
}

bool UKzGameplayAbility_CancelInteraction::IsApproaching(const FGameplayAbilityActorInfo* ActorInfo)
{
	const UAbilitySystemComponent* AbilitySystem = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	return AbilitySystem && AbilitySystem->HasMatchingGameplayTag(KzTags::Interaction::State_Approaching);
}

bool UKzGameplayAbility_CancelInteraction::HasCancelableInteraction(const FGameplayAbilityActorInfo* ActorInfo)
{
	const AActor* Avatar = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	const UKzInteractorComponent* Interactor = Avatar ? Avatar->FindComponentByClass<UKzInteractorComponent>() : nullptr;
	const UKzInteractionSubsystem* Subsystem = Avatar ? Avatar->GetWorld()->GetSubsystem<UKzInteractionSubsystem>() : nullptr;
	const FKzInteraction* Interaction = Interactor && Subsystem ? Subsystem->FindInteraction(Interactor->GetCurrentInteraction()) : nullptr;
	return Interaction && Interaction->IsCancelable();
}

bool UKzGameplayAbility_CancelInteraction::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	return Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags) && HasSomethingToCancel(ActorInfo);
}

void UKzGameplayAbility_CancelInteraction::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

	if (CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		// Walking there is cancelled first: the interaction it would start has not begun yet
		if (IsApproaching(ActorInfo))
		{
			const FGameplayTagContainer ApproachTags(KzTags::Interaction::Ability_Interact.GetTag());
			ActorInfo->AbilitySystemComponent->CancelAbilities(&ApproachTags);
		}
		else if (UKzInteractorComponent* Interactor = ActorInfo->AvatarActor->FindComponentByClass<UKzInteractorComponent>())
		{
			Interactor->EndCurrentInteraction(EKzInteractionEndReason::Released);
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}