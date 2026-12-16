// Copyright 2026 kirzo

#include "Combat/KzDamageExecution.h"
#include "Abilities/KzCombatSet.h"
#include "Abilities/KzHealthSet.h"
#include "Combat/KzCombatTags.h"

namespace
{
	const FGameplayEffectAttributeCaptureDefinition& DamageReductionCapture()
	{
		static const FGameplayEffectAttributeCaptureDefinition Capture(UKzCombatSet::GetDamageReductionAttribute(), EGameplayEffectAttributeCaptureSource::Target, false);
		return Capture;
	}
}

UKzDamageExecution::UKzDamageExecution()
{
	RelevantAttributesToCapture.Add(DamageReductionCapture());
}

void UKzDamageExecution::Execute_Implementation(const FGameplayEffectCustomExecutionParameters& ExecutionParams, FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	const float Damage = Spec.GetSetByCallerMagnitude(KzTags::Combat::Data_Damage, false);
	if (Damage <= 0.0f)
	{
		return;
	}

	FAggregatorEvaluateParameters Parameters;
	Parameters.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	Parameters.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();
	float Reduction = 0.0f;
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DamageReductionCapture(), Parameters, Reduction);

	OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UKzHealthSet::GetDamageAttribute(), EGameplayModOp::Additive, Damage * (1.0f - FMath::Min(Reduction, 1.0f))));
	OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(UKzCombatSet::GetPoiseAttribute(), EGameplayModOp::Additive, -Damage));
}