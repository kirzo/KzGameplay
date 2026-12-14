// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "GameplayDebuggerCategory.h"

/**
 * Combat around a character: its guard and parry window, whom it attacks, who attacks it and how far along, and the last hits it gave or took with
 * their parry timing. While it shows, the world gets what kz.Combat.Draw draws.
 */
class FKzCombatDebuggerCategory : public FGameplayDebuggerCategory
{
public:
	FKzCombatDebuggerCategory();

	static TSharedRef<FGameplayDebuggerCategory> MakeInstance();

	virtual void CollectData(APlayerController* OwnerPC, AActor* DebugActor) override;
	virtual void DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext) override;

private:
	/** Whose combat it shows: the selected actor, or the player's pawn. */
	TWeakObjectPtr<AActor> Fighter;
};
#endif