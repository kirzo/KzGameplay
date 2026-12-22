// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "InputTriggers.h"
#include "KzInputTrigger_YieldToInteraction.generated.h"

/**
 * Triggers while the key is held, like a mapping without triggers, except for presses that begin while the player's interactor has
 * something focused or is in a continuous interaction: those belong to interaction until released. Put it on the mapping that shares
 * its key with interaction, such as the attack button, so the key interacts when there is something to use and attacks otherwise.
 * The interaction action on that key must not consume input, nor this one, or Enhanced Input gives the key to only one of them.
 */
UCLASS(NotBlueprintable, meta = (DisplayName = "Yield To Interaction"))
class KZGAMEPLAY_API UKzInputTrigger_YieldToInteraction : public UInputTrigger
{
	GENERATED_BODY()

public:
	/**
	 * Whether a focus that cannot be used keeps the press too, so the player hears why not. Unticked, the press is this action's, such as an
	 * attack next to something blocked in combat: then put Usable Interaction on the interaction's mapping, or the press is refused there as well.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Trigger Settings")
	bool bYieldWhenBlocked = true;

	/** Whether a press beginning now is for the interactor of PlayerInput's pawn: it is in a continuous interaction or has something focused, usable unless bEvenBlocked. */
	static bool IsPressForInteraction(const UEnhancedPlayerInput* PlayerInput, bool bEvenBlocked);

#if WITH_EDITOR
	/** Warns when the action this trigger sits on consumes input, which the trigger can't work with. */
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

protected:
	virtual ETriggerState UpdateState_Implementation(const UEnhancedPlayerInput* PlayerInput, FInputActionValue ModifiedValue, float DeltaTime) override;
	virtual void ReceiveTriggerReinstanced_Implementation(const UInputTrigger* OldTrigger) override;

private:
	/** Decided as the press begins, so picking the focused thing up while still holding the key doesn't fire the rest of the press. */
	bool bPressYielded = false;
};