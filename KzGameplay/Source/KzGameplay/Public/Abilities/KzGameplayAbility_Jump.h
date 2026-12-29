// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "KzGameplayAbility_Jump.generated.h"

/**
 * Jumps the avatar character on Input.Jump, as the engine's Character Jump ability does: Kz input reaches only Kz abilities that bind its tag,
 * so that one never hears it. Held, the jump goes on for the character's Jump Max Hold Time; let go, it stops, and the shortest tap still jumps.
 * With Jump Max Count above 1 it jumps again in the air. Kz Character Movement's Coyote Time and Jump Buffer Time forgive a press a moment late
 * or early. Not while State.Transporting has its hands busy. Granted by Capability.Jump.
 */
UCLASS()
class KZGAMEPLAY_API UKzGameplayAbility_Jump : public UKzGameplayAbility
{
	GENERATED_BODY()

public:
	UKzGameplayAbility_Jump();

protected:
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	/** Ends it, once the character's next move has jumped if it has yet to. */
	void EndOnceJumped();

	UFUNCTION()
	void HandleMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
};