// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "InputTriggers.h"
#include "KzInputTrigger_UsableInteraction.generated.h"

/**
 * Triggers while the key is held, only for presses that begin while the player's interactor has something focused that can be used or is in
 * a continuous interaction. Put it on the interaction mapping whose key another action shares with a Yield To Interaction that has Yield When
 * Blocked unticked: each press is then for exactly one of the two, and one next to something blocked is not refused on top of the other action.
 */
UCLASS(NotBlueprintable, meta = (DisplayName = "Usable Interaction"))
class KZGAMEPLAY_API UKzInputTrigger_UsableInteraction : public UInputTrigger
{
	GENERATED_BODY()

protected:
	virtual ETriggerState UpdateState_Implementation(const UEnhancedPlayerInput* PlayerInput, FInputActionValue ModifiedValue, float DeltaTime) override;
	virtual void ReceiveTriggerReinstanced_Implementation(const UInputTrigger* OldTrigger) override;

private:
	/** Decided as the press begins, so it lasts until released even if what it used is gone. */
	bool bPressTaken = false;
};