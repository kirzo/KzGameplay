// Copyright 2026 kirzo

#include "Input/KzInputTrigger_UsableInteraction.h"
#include "Input/KzInputTrigger_YieldToInteraction.h"

ETriggerState UKzInputTrigger_UsableInteraction::UpdateState_Implementation(const UEnhancedPlayerInput* PlayerInput, FInputActionValue ModifiedValue, float DeltaTime)
{
	const bool bActuated = IsActuated(ModifiedValue);
	if (bActuated && !IsActuated(LastValue))
	{
		bPressTaken = UKzInputTrigger_YieldToInteraction::IsPressForInteraction(PlayerInput, false);
	}
	return bActuated && bPressTaken ? ETriggerState::Triggered : ETriggerState::None;
}

void UKzInputTrigger_UsableInteraction::ReceiveTriggerReinstanced_Implementation(const UInputTrigger* OldTrigger)
{
	Super::ReceiveTriggerReinstanced_Implementation(OldTrigger);
	bPressTaken = CastChecked<UKzInputTrigger_UsableInteraction>(OldTrigger)->bPressTaken;
}