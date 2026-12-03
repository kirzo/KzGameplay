// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintAsyncActionBase.h"
#include "KzSaveAsyncActions.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FKzSaveActionPin);

/** Save Game and Load Game of the Kz Save Subsystem, telling when the file is written or read. */
UCLASS()
class KZGAMEPLAY_API UKzSaveAsyncAction : public UBlueprintAsyncActionBase
{
	GENERATED_BODY()

public:
	/** Saves the game being played in Slot, or in the oldest autosave slot with Autosave. Label is the header's place name. */
	UFUNCTION(BlueprintCallable, Category = "Save", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Save Game"))
	static UKzSaveAsyncAction* SaveGameAsync(const UObject* WorldContextObject, const FString& Slot, FText Label, bool bAutosave = false);

	/** Reads Slot and makes it the game being played. Opening its map is up to the caller, or to Continue Game of the checkpoints. */
	UFUNCTION(BlueprintCallable, Category = "Save", meta = (BlueprintInternalUseOnly = "true", WorldContext = "WorldContextObject", DisplayName = "Load Game"))
	static UKzSaveAsyncAction* LoadGameAsync(const UObject* WorldContextObject, const FString& Slot);

	UPROPERTY(BlueprintAssignable)
	FKzSaveActionPin OnCompleted;

	UPROPERTY(BlueprintAssignable)
	FKzSaveActionPin OnFailed;

	virtual void Activate() override;

private:
	TWeakObjectPtr<const UObject> WorldContext;
	FString TargetSlot;
	FText SaveLabel;
	bool bIsAutosave = false;
	bool bLoad = false;

	void Finish(bool bSuccess);
};