// Copyright 2026 kirzo

#include "Abilities/KzEffectApplication.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"

FActiveGameplayEffectHandle FKzEffectApplication::Apply(UAbilitySystemComponent& Source, UAbilitySystemComponent& Target, const FGameplayEffectContextHandle& Context) const
{
	const FGameplayEffectSpecHandle Spec = Effect ? Source.MakeOutgoingSpec(Effect, 1.0f, Context) : FGameplayEffectSpecHandle();
	if (!Spec.IsValid())
	{
		return FActiveGameplayEffectHandle();
	}

	for (const TPair<FGameplayTag, FKzFloatRange>& Magnitude : Magnitudes)
	{
		Spec.Data->SetSetByCallerMagnitude(Magnitude.Key, Magnitude.Value.GetRandom());
	}
	return Source.ApplyGameplayEffectSpecToTarget(*Spec.Data, &Target);
}

FString FKzEffectApplication::GetEffectName() const
{
	FString Name = Effect ? Effect->GetName() : FString();
	Name.RemoveFromEnd(TEXT("_C"));
	return Name;
}