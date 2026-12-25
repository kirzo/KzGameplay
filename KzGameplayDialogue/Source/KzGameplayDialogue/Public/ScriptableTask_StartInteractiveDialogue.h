// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "ScriptableTask_StartInteractiveDialogue.generated.h"

class AActor;
class AKzInteractiveDialogue;

/** Starts an interactive dialogue from anywhere, whatever its Starts On says. Its rules and conditions still decide. */
UCLASS(DisplayName = "Start Interactive Dialogue", meta = (TaskCategory = "Dialogue"))
class KZGAMEPLAYDIALOGUE_API UScriptableTask_StartInteractiveDialogue : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	TObjectPtr<AKzInteractiveDialogue> Dialogue;

	/** For whom it starts. None takes the first player. */
	UPROPERTY(EditAnywhere, Category = "Dialogue")
	TObjectPtr<AActor> Player;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};