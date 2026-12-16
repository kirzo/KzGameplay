// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "KzCombatSet.generated.h"

/**
 * How a character holds up under damage, read by the Kz Damage execution.
 * - Damage Reduction: the share of the damage it does not take, such as 0.5 for half. Sources add up, up to 1; below 0 it takes more.
 * - Poise and MaxPoise: what hits take off before its super armor breaks. Raising MaxPoise, such as an effect that gives super armor, fills Poise by as
 *   much. Damage that empties Poise removes every effect that raises MaxPoise, and with them the State.SuperArmor they gave, before the hit's reaction.
 */
UCLASS()
class KZGAMEPLAY_API UKzCombatSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, DamageReduction)
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, Poise)
	ATTRIBUTE_ACCESSORS_BASIC(UKzCombatSet, MaxPoise)

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

private:
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_DamageReduction, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData DamageReduction;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Poise, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData Poise;

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxPoise, Category = "Combat", meta = (AllowPrivateAccess = true))
	FGameplayAttributeData MaxPoise;

	UFUNCTION()
	void OnRep_DamageReduction(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_Poise(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxPoise(const FGameplayAttributeData& OldValue);

	void ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const;
};