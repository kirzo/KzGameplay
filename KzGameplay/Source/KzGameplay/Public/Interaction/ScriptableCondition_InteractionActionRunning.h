// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableConditions/ScriptableCondition.h"
#include "ScriptableCondition_InteractionActionRunning.generated.h"

class UKzInteractableComponent;

/**
 * True while the interactable's Interaction Action is still running, such as a line it plays.
 * Negated in one of its rules, the interactable cannot be used again until the action ends.
 * Does not see the copy that End With Interaction Action runs; there the interaction already lasts as long as the action.
 */
UCLASS(DisplayName = "Interaction Action Running", meta = (ConditionCategory = "Gameplay|Interaction"))
class KZGAMEPLAY_API UScriptableCondition_InteractionActionRunning : public UScriptableCondition
{
	GENERATED_BODY()

protected:
	/** The interactable being asked. */
	UPROPERTY(EditAnywhere, Category = "Condition", meta = (ScriptableContext))
	TObjectPtr<UKzInteractableComponent> Interactable;

	virtual bool Evaluate_Implementation() const override;
};