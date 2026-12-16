// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "ScriptableTask_LookAt.generated.h"

class UKzLookAtComponent;

/**
 * Makes an actor's Look At look at a target while it runs. It never finishes by itself: it belongs in an action that stops it, such as a
 * volume's, which does when the actor leaves, or an interactable's While Action. An actor without a Look At skips it.
 */
UCLASS(DisplayName = "Look At", meta = (TaskCategory = "Animation"))
class KZGAMEPLAY_API UScriptableTask_LookAt : public UScriptableTask
{
	GENERATED_BODY()

public:
	/** Who looks, such as the actor inside a volume. */
	UPROPERTY(EditAnywhere, Category = "Look At", meta = (ScriptableContext))
	TObjectPtr<AActor> Actor;

	UPROPERTY(EditAnywhere, Category = "Look At")
	TObjectPtr<AActor> Target;

	/** On the target's mesh. None looks at its eyes. */
	UPROPERTY(EditAnywhere, Category = "Look At")
	FName Socket;

	/** Over the actor's other requests with a lower one. */
	UPROPERTY(EditAnywhere, Category = "Look At")
	int32 Priority = 0;

	virtual bool IsStoppable() const override { return true; }

protected:
	virtual void BeginTask() override;
	virtual void StopTask() override;

private:
	TWeakObjectPtr<UKzLookAtComponent> AppliedTo;
};