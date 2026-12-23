// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "ScriptableTask_StartEncounter.generated.h"

class AActor;

/** Starts an encounter from anywhere, such as a dialogue or a lever. One that already started or ended stays as it is. */
UCLASS(DisplayName = "Start Encounter", meta = (TaskCategory = "Gameplay|Encounter"))
class KZAI_API UScriptableTask_StartEncounter : public UScriptableTask
{
	GENERATED_BODY()

public:
	/** An Encounter, or any actor with an Encounter Component. */
	UPROPERTY(EditAnywhere, Category = "Encounter")
	TObjectPtr<AActor> Encounter;

	/** Whom it starts against. None takes the player. */
	UPROPERTY(EditAnywhere, Category = "Encounter")
	TObjectPtr<AActor> Target;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};