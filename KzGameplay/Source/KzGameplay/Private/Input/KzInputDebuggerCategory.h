// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "GameplayDebuggerCategory.h"

/**
 * Input of a pawn: its profiles; a row per input with its state, value, ignores and modifiers; the press kept for a Cancel Window; and its
 * last presses and releases with what came of them. In the world, an arrow where Move takes it and another where it is asked to go.
 */
class FKzInputDebuggerCategory : public FGameplayDebuggerCategory
{
public:
	FKzInputDebuggerCategory();

	static TSharedRef<FGameplayDebuggerCategory> MakeInstance();

	virtual void CollectData(APlayerController* OwnerPC, AActor* DebugActor) override;
	virtual void DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext) override;

private:
	/** Whose input it shows: the selected actor, or the player's pawn. */
	TWeakObjectPtr<AActor> Avatar;
};
#endif