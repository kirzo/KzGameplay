// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"

class AActor;

/** What a task that presses inputs has set. */
struct FKzInputPressSettings
{
	const TArray<FGameplayTag>& Inputs;

	/** What the pawn must match for the next press. Empty presses them all at once. */
	const FGameplayTagQuery& NextWhen;
	bool bLoop = false;
	bool bHoldLast = false;
};

/** Presses a pawn's inputs in order through its input handler, as a player would, for whatever task drives it: an AI's or an action's. */
struct KZGAMEPLAY_API FKzInputPresses
{
	/** Presses the first, or all of them with nothing to wait for between them. False when the pawn has no input handler. */
	bool Begin(const AActor* Pawn, const FKzInputPressSettings& Settings);

	/** Presses the next one as the pawn starts matching Next When. Each frame. */
	void Update(const AActor* Pawn, const FKzInputPressSettings& Settings);

	/** Lets go of the last one, if it is held. */
	void End(const AActor* Pawn, const FKzInputPressSettings& Settings);

	/** Nothing left to press nor held: it has done all it had to. */
	bool IsDone(const FKzInputPressSettings& Settings) const;

	/** Such as "Press Input.Attack -> Input.Block". */
	static FString Describe(const FKzInputPressSettings& Settings);

private:
	int32 Pressed = 0;

	/** Whether the pawn matched Next When on the last update, so each press waits for it to start matching again. */
	bool bMatched = false;

	void PressNext(const AActor* Pawn, const FKzInputPressSettings& Settings);
};