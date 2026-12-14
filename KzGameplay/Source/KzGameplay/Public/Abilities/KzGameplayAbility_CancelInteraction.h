// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "KzGameplayAbility_CancelInteraction.generated.h"

/**
 * On Input.Cancel, stops walking to an interaction spot (UKzGameplayAbility_Interact) or, if not walking, ends the interaction the avatar is
 * in when the interactable made it cancelable (FKzInteraction::SetCancelable), as letting go of something held. With neither it does not
 * activate, so the input is free for anything else bound to it. Grant it next to UKzGameplayAbility_Interact.
 */
UCLASS()
class KZGAMEPLAY_API UKzGameplayAbility_CancelInteraction : public UKzGameplayAbility
{
	GENERATED_BODY()

public:
	UKzGameplayAbility_CancelInteraction();

	/** Only with something to cancel: kept, a press would drop whatever was picked up after it. */
	virtual bool CanKeepInput(const FGameplayAbilityActorInfo* ActorInfo) const override { return HasSomethingToCancel(ActorInfo); }

protected:
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

private:
	static bool IsApproaching(const FGameplayAbilityActorInfo* ActorInfo);
	static bool HasCancelableInteraction(const FGameplayAbilityActorInfo* ActorInfo);
	static bool HasSomethingToCancel(const FGameplayAbilityActorInfo* ActorInfo) { return IsApproaching(ActorInfo) || HasCancelableInteraction(ActorInfo); }
};