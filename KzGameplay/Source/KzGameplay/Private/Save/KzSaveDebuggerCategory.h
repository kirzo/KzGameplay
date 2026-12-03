// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "GameplayDebuggerCategory.h"

/** The save: the slot being played, the current checkpoint, the participants and the actors with a Kz Save Component, each named over itself. */
class FKzSaveDebuggerCategory : public FGameplayDebuggerCategory
{
public:
	FKzSaveDebuggerCategory();

	static TSharedRef<FGameplayDebuggerCategory> MakeInstance();

	virtual void DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext) override;
};
#endif