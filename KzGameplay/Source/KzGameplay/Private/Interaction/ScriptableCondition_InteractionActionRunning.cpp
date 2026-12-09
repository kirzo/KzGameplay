// Copyright 2026 kirzo

#include "Interaction/ScriptableCondition_InteractionActionRunning.h"
#include "Interaction/KzInteractableComponent.h"

bool UScriptableCondition_InteractionActionRunning::Evaluate_Implementation() const
{
	return IsValid(Interactable) && Interactable->InteractionAction.IsRunning();
}