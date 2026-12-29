// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "Chaos/ChaosEngineInterface.h"
#include "KzGameplayAbility_Slide.generated.h"

class ACharacter;

/**
 * Slides along the ground with the speed it came with, until it runs out of it, leaves the ground or the ability is cancelled. It only has
 * State.Sliding: how it slides is up to the Movement Profile the avatar's database has for that tag, one with Coast. Started by an input, letting go
 * of it ends the slide; an Owned Tag Present trigger instead slides for as long as the avatar has the tag, such as State.Blocking to slide with the
 * guard up.
 */
UCLASS()
class KZGAMEPLAY_API UKzGameplayAbility_Slide : public UKzGameplayAbility
{
	GENERATED_BODY()

public:
	UKzGameplayAbility_Slide();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

	/** Too slow at the press, it doesn't slide later. */
	virtual bool CanKeepInput(const FGameplayAbilityActorInfo* ActorInfo) const override { return false; }

protected:
	/** Slower than this it doesn't start. */
	UPROPERTY(EditDefaultsOnly, Category = "Slide", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float MinSpeed = 350.0f;

	/** Slower than this it is over. */
	UPROPERTY(EditDefaultsOnly, Category = "Slide", meta = (ClampMin = "0", Units = "CentimetersPerSecond"))
	float EndSpeed = 100.0f;

	/**
	 * On for as long as it slides, such as the snow it raises. It carries the physical material of the ground and starts again on another surface, so
	 * each effect's Allowed Surface Types choose what every surface shows, if anything.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Slide", meta = (Categories = "GameplayCue"))
	FGameplayTag Cue;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void InputReleased(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	/** Surface the cue is on for. Unset, no cue. */
	TOptional<EPhysicalSurface> CueSurface;

	UFUNCTION()
	void OnMovementUpdated(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);

	void UpdateCue(ACharacter& Character);
};