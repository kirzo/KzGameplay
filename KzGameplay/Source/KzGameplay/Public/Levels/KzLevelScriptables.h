// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "KzLevelScriptables.generated.h"

class AKzLevelGate;

/** Crosses a gate of the Level Graph, such as from a lever or a cinematic, if nothing it asks for is missing. */
UCLASS(DisplayName = "Cross Gate", meta = (TaskCategory = "Gameplay|Levels"))
class KZGAMEPLAY_API UScriptableTask_CrossGate : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Gate")
	TObjectPtr<AKzLevelGate> Gate;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};