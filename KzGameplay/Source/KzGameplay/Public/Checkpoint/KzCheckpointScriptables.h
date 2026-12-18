// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableConditions/ScriptableCondition.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "KzCheckpointScriptables.generated.h"

class AKzCheckpoint;

/** Activates a checkpoint, as the player entering it would. */
UCLASS(DisplayName = "Activate Checkpoint", meta = (TaskCategory = "Gameplay|Checkpoint"))
class KZGAMEPLAY_API UScriptableTask_ActivateCheckpoint : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	TObjectPtr<AKzCheckpoint> Checkpoint;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};

/** Back to the last save, at its checkpoint, such as after dying. */
UCLASS(DisplayName = "Restart From Checkpoint", meta = (TaskCategory = "Gameplay|Checkpoint"))
class KZGAMEPLAY_API UScriptableTask_RestartFromCheckpoint : public UScriptableTask
{
	GENERATED_BODY()

public:
	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;
};

/** Takes the player to a checkpoint, keeping the game; with New Game, a new game with the Facts of its checkpoint and of those before it. */
UCLASS(DisplayName = "Travel To Checkpoint", meta = (TaskCategory = "Gameplay|Checkpoint"))
class KZGAMEPLAY_API UScriptableTask_TravelToCheckpoint : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	TObjectPtr<AKzCheckpoint> Checkpoint;

	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	bool bNewGame = false;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};

/** Whether a checkpoint is the current one. */
UCLASS(DisplayName = "Is Current Checkpoint", meta = (ConditionCategory = "Gameplay|Checkpoint"))
class KZGAMEPLAY_API UScriptableCondition_IsCurrentCheckpoint : public UScriptableCondition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Condition")
	TObjectPtr<AKzCheckpoint> Checkpoint;

protected:
	virtual bool Evaluate_Implementation() const override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};