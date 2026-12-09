// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "ScriptableTask_HideUILayers.generated.h"

class AKzHUD;

/**
 * Hides UI layers on a KzHUD: the owner's, when the action runs on a HUD or on one of its components, or else the first local player's.
 * Each layer fades out by its Fade Out Time.
 */
UCLASS(DisplayName = "Hide UI Layers", meta = (TaskCategory = "UI"))
class KZGAMEPLAYUI_API UScriptableTask_HideUILayers : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "UI", meta = (Categories = "UI.Layer"))
	FGameplayTagContainer Layers;

	/** If true, calling Reset() on this task shows the layers again. */
	UPROPERTY(EditAnywhere, Category = "UI")
	bool bRevertOnReset = false;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;
	virtual void ResetTask() override;

private:
	TWeakObjectPtr<AKzHUD> HiddenOn;
	FGameplayTagContainer HiddenLayers;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif
};