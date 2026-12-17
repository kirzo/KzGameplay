// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayEffectTypes.h"
#include "GameplayTagContainer.h"
#include "Math/KzFloatRange.h"
#include "Templates/SubclassOf.h"
#include "KzEffectApplication.generated.h"

class UAbilitySystemComponent;
class UGameplayEffect;

/** A gameplay effect to apply and the Set By Caller values it reads, such as Data.Duration for how long it lasts. Each value is a random one in its range, every time it is applied. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzEffectApplication
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	TSubclassOf<UGameplayEffect> Effect;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (Categories = "Data", ForceInlineRow))
	TMap<FGameplayTag, FKzFloatRange> Magnitudes;

	/** Applies it from Source to Target, with Values as Set By Caller magnitudes that its own Magnitudes override. */
	FActiveGameplayEffectHandle Apply(UAbilitySystemComponent& Source, UAbilitySystemComponent& Target, const FGameplayEffectContextHandle& Context, const TMap<FGameplayTag, float>& Values = {}) const;

	/** The effect's name without the Blueprint suffix, for notify names. Empty without one. */
	FString GetEffectName() const;
};