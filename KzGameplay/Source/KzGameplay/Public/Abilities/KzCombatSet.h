// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "KzCombatSet.generated.h"

/**
 * How a character deals and holds up under damage, read by combo hits and the Kz Damage execution.
 * - Base Damage: what each of its combo hits deals before the hit's multiplier, its own plus what its weapon adds with its Equipped Effects. Never below 0.
 * - Damage Reduction: the share of the damage it does not take, such as 0.5 for half. Sources add up, up to 1; below 0 it takes more.
 * - Poise and MaxPoise: what hits take off before its super armor breaks. Raising MaxPoise, such as an effect that gives super armor, fills Poise by as
 *   much. Damage that empties Poise removes every effect that raises MaxPoise, and with them the State.SuperArmor they gave, before the hit's reaction.
 * - Guard and MaxGuard: what blocked hits take off, as the defense graphs say. Raising MaxGuard, such as an item's Equipped Effects, fills Guard by
 *   as much. What breaks the guard, brings it back and stops it is up to effects and defense graphs.
 * - Guard Damage: a meta attribute, whatever adds to it comes off Guard, such as an effect that adds Data.GuardDamage.
 */
UCLASS()
class KZGAMEPLAY_API UKzCombatSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, BaseDamage)
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, DamageReduction)
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, Poise)
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, MaxPoise)
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, Guard)
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, MaxGuard)
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, GuardDamage)

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

private:
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_BaseDamage, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData BaseDamage;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_DamageReduction, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData DamageReduction;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Poise, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData Poise;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxPoise, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData MaxPoise;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Guard, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData Guard;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxGuard, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData MaxGuard;

	UPROPERTY(BlueprintReadOnly, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData GuardDamage;

	UFUNCTION()
	void OnRep_BaseDamage(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_DamageReduction(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_Poise(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxPoise(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_Guard(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxGuard(const FGameplayAttributeData& OldValue);

	void ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;
};