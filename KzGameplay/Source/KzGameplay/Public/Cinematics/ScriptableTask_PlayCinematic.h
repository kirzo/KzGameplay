// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Cinematics/KzCinematicSubsystem.h"
#include "KzCinematicTransition.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "ScriptableTask_PlayCinematic.generated.h"

class APlayerController;
class UKzCinematicPlayer;
class ULevelSequence;

/**
 * Plays a level sequence as a cinematic, with a way in and a way out, and ends when both are over. The first player is in cinematic mode
 * meanwhile. Stopped, it cuts the sequence, and a Blend out still travels back.
 */
UCLASS(DisplayName = "Play Cinematic", meta = (TaskCategory = "Gameplay|Cinematic"))
class KZGAMEPLAY_API UScriptableTask_PlayCinematic : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Cinematic")
	TObjectPtr<ULevelSequence> Sequence;

	/** How it goes from gameplay to the sequence. */
	UPROPERTY(EditAnywhere, Category = "Cinematic")
	FKzCinematicTransition Enter;

	/** How it goes back to gameplay. */
	UPROPERTY(EditAnywhere, Category = "Cinematic")
	FKzCinematicTransition Exit;

	UPROPERTY(EditAnywhere, Category = "Cinematic", meta = (ShowOnlyInnerProperties))
	FKzCinematicSettings Settings;

	virtual bool IsStoppable() const override { return true; }

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif

protected:
	virtual void BeginTask() override;
	virtual void StopTask() override;
	virtual void ResetTask() override;

private:
	void HandleEnded(UKzCinematicPlayer* InCinematic, bool bCompleted);
	void Cut();
	void LeaveCinematicMode();

	UPROPERTY(Transient)
	TObjectPtr<UKzCinematicPlayer> Cinematic;

	TWeakObjectPtr<APlayerController> Player;
};