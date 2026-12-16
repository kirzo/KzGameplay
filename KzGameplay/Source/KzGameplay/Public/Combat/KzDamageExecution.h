// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffectExecutionCalculation.h"
#include "KzDamageExecution.generated.h"

/**
 * A damage effect's execution: takes Data.Damage, as a combo hit sends it, off the target's health, less its Damage Reduction, and the whole of it off
 * its Poise.
 */
UCLASS(DisplayName = "Kz Damage")
class KZGAMEPLAY_API UKzDamageExecution : public UGameplayEffectExecutionCalculation
{
	GENERATED_BODY()

public:
	UKzDamageExecution();

	virtual void Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams, FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const override;
};