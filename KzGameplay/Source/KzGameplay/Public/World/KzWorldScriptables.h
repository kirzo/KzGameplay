// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "KzWorldScriptables.generated.h"

class UDataLayerAsset;

/** Loads, activates or unloads a data layer of World Partition, such as the props of a chapter. */
UCLASS(DisplayName = "Set Data Layer", meta = (TaskCategory = "Gameplay|World"))
class KZGAMEPLAY_API UScriptableTask_SetDataLayer : public UScriptableTask
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Data Layer")
	TObjectPtr<UDataLayerAsset> DataLayer;

	UPROPERTY(EditAnywhere, Category = "Data Layer")
	EDataLayerRuntimeState State = EDataLayerRuntimeState::Activated;

	/** Its child layers too. */
	UPROPERTY(EditAnywhere, Category = "Data Layer")
	bool bRecursive = false;

	/** If true, calling Reset() on this task puts the layer back as it was. */
	UPROPERTY(EditAnywhere, Category = "Data Layer")
	bool bRevertOnReset = false;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;
	virtual void ResetTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif

private:
	TOptional<EDataLayerRuntimeState> Previous;
};

/** Switches a Kz Toggleable actor on or off, such as a limit or a door. */
UCLASS(DisplayName = "Set Enabled", meta = (TaskCategory = "Gameplay|World"))
class KZGAMEPLAY_API UScriptableTask_SetEnabled : public UScriptableTask
{
	GENERATED_BODY()

public:
	/** Empty, the actor that holds this action, such as a torch that lights itself. */
	UPROPERTY(EditAnywhere, Category = "Toggle", meta = (MustImplement = "/Script/KzLib.KzToggleable"))
	TObjectPtr<AActor> Target;

	UPROPERTY(EditAnywhere, Category = "Toggle")
	bool bEnable = true;

	/** If true, calling Reset() on this task switches it the other way. */
	UPROPERTY(EditAnywhere, Category = "Toggle")
	bool bRevertOnReset = false;

	virtual bool IsStoppable() const override { return false; }

protected:
	virtual void BeginTask() override;
	virtual void ResetTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif

private:
	/** A binding that finds nothing leaves it null: it was meant for someone else. */
	AActor* ResolveTarget() const;

	bool bApplied = false;
};