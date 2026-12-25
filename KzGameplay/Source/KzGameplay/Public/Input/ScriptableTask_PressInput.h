// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Input/KzInputPresses.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "ScriptableTask_PressInput.generated.h"

/**
 * Presses a pawn's inputs as its player would, so it does what they do: attack, block, jump. It ends after the last press; with Loop or
 * Hold Last it goes on until it is stopped, so in a sequence those belong in a range and not in a single key.
 */
UCLASS(DisplayName = "Press Input", meta = (TaskCategory = "Gameplay|Input"))
class KZGAMEPLAY_API UScriptableTask_PressInput : public UScriptableTask
{
	GENERATED_BODY()

public:
	UScriptableTask_PressInput();

	/** The pawn whose inputs it presses, through its input handler. */
	UPROPERTY(EditAnywhere, Category = "Press", meta = (ScriptableContext))
	TObjectPtr<AActor> Actor;

	/** Pressed in order: the first at once, each next one as the pawn starts matching Next When. */
	UPROPERTY(EditAnywhere, Category = "Press", meta = (Categories = "Input"))
	TArray<FGameplayTag> Inputs;

	/** What the pawn must match for the next press, such as State.ComboWindow to chain a combo. Empty presses them all at once. */
	UPROPERTY(EditAnywhere, Category = "Press")
	FGameplayTagQuery NextWhen;

	/** Starts the list again after its last input, on each new match of Next When, until the task is stopped. */
	UPROPERTY(EditAnywhere, Category = "Press")
	bool bLoop = false;

	/** Keeps the last input held until the task is stopped, as for blocking. Off, every press is a tap. */
	UPROPERTY(EditAnywhere, Category = "Press", meta = (EditCondition = "!bLoop", EditConditionHides))
	bool bHoldLast = false;

	virtual bool IsStoppable() const override { return true; }

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif

protected:
	virtual void BeginTask() override;
	virtual void StopTask() override;
	virtual void ResetTask() override;
	virtual void Tick(float DeltaTime) override;

private:
	FKzInputPressSettings GetSettings() const { return { Inputs, NextWhen, bLoop, bHoldLast }; }

	FKzInputPresses Presses;
};