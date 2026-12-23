// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/KzGameplayAbility.h"
#include "Combat/KzCombatTypes.h"
#include "Engine/EngineTypes.h"
#include "KzGameplayAbility_Combo.generated.h"

class UKzComboGraph;
class UKzComboInstance;
class UKzItemDefinition;

/**
 * Plays the combo of the item in a slot with an Attack fragment or, without one, the combo graph it was granted with as Source Object, or else its own. So one
 * ability serves every character: each capability set grants it with that character's unarmed combo. Starts it with the input that activated it,
 * hands it the presses of the combo's inputs while it runs, and applies what it hits. Ends with the combo.
 */
UCLASS()
class KZGAMEPLAY_API UKzGameplayAbility_Combo : public UKzGameplayAbility
{
	GENERATED_BODY()

public:
	UKzGameplayAbility_Combo();

protected:
	/** The slot whose item's Attack fragment gives the combo. */
	UPROPERTY(EditDefaultsOnly, Category = "Combo", meta = (Categories = "Equipment.Slot"))
	FGameplayTag WeaponSlot;

	/** The combo without an Attack item in the slot nor a combo graph as Source Object, such as punches. */
	UPROPERTY(EditDefaultsOnly, Category = "Combo|Unarmed")
	TObjectPtr<UKzComboGraph> UnarmedCombo;

	/** Abilities that may cut the combo only inside an attack's Cancel Windows, such as dodging and blocking. */
	UPROPERTY(EditDefaultsOnly, Category = "Combo")
	FGameplayTagContainer CancelableBy;

	virtual void PreActivate(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, FOnGameplayAbilityEnded::FDelegate* OnGameplayAbilityEndedDelegate, const FGameplayEventData* TriggerEventData = nullptr) override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	/** The avatar's tags as it pressed, before activating cancelled anything, which the first attack's branches read. */
	FGameplayTagContainer StartTags;

	/** Where the next attack aims: where a player's stick points. Zero, where it faces, for an AI, whose move input is only where it walks. */
	FVector GetAttackDirection() const;

	UFUNCTION()
	void OnInputPressed(FGameplayTag Input);

	UFUNCTION()
	void OnComboHit(const FKzComboHit& Hit);

	UFUNCTION()
	void OnComboEnded(bool bInterrupted);

	UFUNCTION()
	void OnCancelable(bool bCancelable);

	UPROPERTY()
	TObjectPtr<UKzComboInstance> Instance;

	UPROPERTY()
	TObjectPtr<const UKzItemDefinition> Item;
};