// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "GameplayDebuggerCategory.h"

/** The facts there, with their counts and those of the profile marked, and the latest changes with who made them. */
class FKzFactsDebuggerCategory : public FGameplayDebuggerCategory
{
public:
	FKzFactsDebuggerCategory();

	static TSharedRef<FGameplayDebuggerCategory> MakeInstance();

	virtual void DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext) override;
};
#endif