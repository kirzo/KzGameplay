// Copyright 2026 kirzo

#include "Abilities/KzCombatSet.h"
#include "GameplayEffect.h"
#include "GameplayEffectExtension.h"
#include "Net/UnrealNetwork.h"

void UKzCombatSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION_NOTIFY(UKzCombatSet, BaseDamage, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UKzCombatSet, DamageReduction, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UKzCombatSet, Poise, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UKzCombatSet, MaxPoise, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UKzCombatSet, Guard, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UKzCombatSet, MaxGuard, COND_None, REPNOTIFY_Always);
}

void UKzCombatSet::OnRep_BaseDamage(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UKzCombatSet, BaseDamage, OldValue);
}

void UKzCombatSet::OnRep_DamageReduction(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UKzCombatSet, DamageReduction, OldValue);
}

void UKzCombatSet::OnRep_Poise(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UKzCombatSet, Poise, OldValue);
}

void UKzCombatSet::OnRep_MaxPoise(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UKzCombatSet, MaxPoise, OldValue);
}

void UKzCombatSet::OnRep_Guard(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UKzCombatSet, Guard, OldValue);
}

void UKzCombatSet::OnRep_MaxGuard(const FGameplayAttributeData& OldValue)
{
	GAMEPLAYATTRIBUTE_REPNOTIFY(UKzCombatSet, MaxGuard, OldValue);
}

void UKzCombatSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const
{
	Super::PreAttributeBaseChange(Attribute, NewValue);
	ClampAttribute(Attribute, NewValue);
}

void UKzCombatSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);
	ClampAttribute(Attribute, NewValue);
}

void UKzCombatSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);
	if (Attribute == GetMaxPoiseAttribute())
	{
		// Raising it fills Poise by as much, so each super armor starts whole; lowering it only clamps
		SetPoise(NewValue > OldValue ? GetPoise() + NewValue - OldValue : FMath::Min(GetPoise(), NewValue));
	}
	else if (Attribute == GetMaxGuardAttribute())
	{
		SetGuard(NewValue > OldValue ? GetGuard() + NewValue - OldValue : FMath::Min(GetGuard(), NewValue));
	}
}

void UKzCombatSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);
	if (Data.EvaluatedData.Attribute == GetPoiseAttribute() && Data.EvaluatedData.Magnitude < 0.0f && GetPoise() <= 0.0f && GetMaxPoise() > 0.0f)
	{
		FGameplayEffectQuery Query;
		Query.ModifyingAttribute = GetMaxPoiseAttribute();
		GetOwningAbilitySystemComponent()->RemoveActiveEffects(Query);
	}
	else if (Data.EvaluatedData.Attribute == GetGuardDamageAttribute())
	{
		SetGuard(GetGuard() - GetGuardDamage());
		SetGuardDamage(0.0f);
	}
}

void UKzCombatSet::ClampAttribute(const FGameplayAttribute& Attribute, float& NewValue) const
{
	if (Attribute == GetPoiseAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxPoise());
	}
	else if (Attribute == GetGuardAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.0f, GetMaxGuard());
	}
	else if (Attribute == GetDamageReductionAttribute())
	{
		NewValue = FMath::Min(NewValue, 1.0f);
	}
	else if (Attribute == GetBaseDamageAttribute())
	{
		NewValue = FMath::Max(NewValue, 0.0f);
	}
}