// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "KzGameplayAbility_Interact.generated.h"

class UKzAnimationSource;
class UKzInteractableComponent;
class UKzInteractorComponent;

/**
 * Interacts with what the avatar's interactor focuses, on Input.Interact: an interaction that lasts lives on in the subsystem, and what goes
 * with it triggers on Interaction.Begun instead. With bApproachSpot, an interactable with an interaction spot is walked to first and used on
 * arrival, so that an interaction which holds the avatar to its spot never starts out of reach; the ability lives only that long, with
 * State.Approaching, and Input.Cancel stops it. Granted by Capability.Interact. Picking up an item is the item's own answer to the interaction.
 */
UCLASS()
class KZGAMEPLAY_API UKzGameplayAbility_Interact : public UKzGameplayAbility
{
	GENERATED_BODY()

public:
	UKzGameplayAbility_Interact();

	/** Walks the avatar to the interaction spot of what it interacts with, if it has one, and interacts on arrival. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Interaction")
	bool bApproachSpot = true;

	/** Seconds the walk may take: past it the avatar is placed on the spot. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Interaction", meta = (ClampMin = 0.0, Units = "s", EditCondition = "bApproachSpot"))
	float ApproachTimeout = 2.0f;

	/**
	 * Played when it is so close that it steps onto the spot instead of walking there, with Direction.Front or Direction.Back in its context for the
	 * way it steps. By default the avatar's database answers Animation.Step; with no answer it slides there.
	 */
	UPROPERTY(EditDefaultsOnly, Instanced, Category = "Interaction", meta = (EditCondition = "bApproachSpot", EditConditionHides))
	TObjectPtr<UKzAnimationSource> StepAnimation;

	/** Only with a focus: a press with nothing to interact with, kept, would pick up whatever came into focus later, as during a dodge. */
	virtual bool CanKeepInput(const FGameplayAbilityActorInfo* ActorInfo) const override;

protected:
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	/** What the press was for, kept while walking there whatever comes into focus on the way. */
	UPROPERTY(Transient)
	TObjectPtr<UKzInteractableComponent> ApproachTarget;

	/** Whether the avatar has State.Approaching from us: only while it walks, not while it interacts on arrival. */
	bool bApproaching = false;

	UFUNCTION()
	void OnApproached(bool bWasTeleported);

	void SetApproaching(bool bInApproaching);

	static UKzInteractorComponent* GetInteractor(const FGameplayAbilityActorInfo* ActorInfo);
};