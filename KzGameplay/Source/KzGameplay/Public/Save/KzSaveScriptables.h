// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "KzSaveScriptables.generated.h"

/** Saves the game in a slot, or in the oldest autosave slot. Finishes when the file is written. */
UCLASS(DisplayName = "Save Game", meta = (TaskCategory = "Gameplay|Save"))
class KZGAMEPLAY_API UScriptableTask_SaveGame : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Save")
	bool bAutosave = true;

	UPROPERTY(EditAnywhere, Category = "Save", meta = (EditCondition = "!bAutosave", EditConditionHides))
	FString Slot;

	/** The header's place name, such as where the player is. */
	UPROPERTY(EditAnywhere, Category = "Save")
	FText Label;

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};

/** Forgets what was saved of the actors in a reset group, such as enemies that come back when the player rests. */
UCLASS(DisplayName = "Forget Save Group", meta = (TaskCategory = "Gameplay|Save"))
class KZGAMEPLAY_API UScriptableTask_ForgetSaveGroup : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Save")
	FGameplayTag Group;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};