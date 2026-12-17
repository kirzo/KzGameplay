// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "GameplayDebuggerCategory.h"

/**
 * Where a character's head looks: what it looks at and who asked; in the world, the head's frame, a ray where it faces as far as its target,
 * the point the Look At gives it, the target before the limits, and Max Yaw to either side.
 */
class FKzLookAtDebuggerCategory : public FGameplayDebuggerCategory
{
public:
	FKzLookAtDebuggerCategory();

	static TSharedRef<FGameplayDebuggerCategory> MakeInstance();

	virtual void CollectData(APlayerController* OwnerPC, AActor* DebugActor) override;
	virtual void DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext) override;

private:
	void ToggleChain();

	bool bWholeChain = false;

	/** Whose Look At it shows: the selected actor, or the player's pawn. */
	TWeakObjectPtr<AActor> User;
};
#endif