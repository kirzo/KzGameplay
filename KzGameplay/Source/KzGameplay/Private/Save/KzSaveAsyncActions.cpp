// Copyright 2026 kirzo

#include "Save/KzSaveAsyncActions.h"
#include "Save/KzSaveSubsystem.h"

UKzSaveAsyncAction* UKzSaveAsyncAction::SaveGameAsync(const UObject* WorldContextObject, const FString& Slot, FText Label, bool bAutosave)
{
	UKzSaveAsyncAction* Action = NewObject<UKzSaveAsyncAction>();
	Action->WorldContext = WorldContextObject;
	Action->TargetSlot = Slot;
	Action->SaveLabel = Label;
	Action->bIsAutosave = bAutosave;
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

UKzSaveAsyncAction* UKzSaveAsyncAction::LoadGameAsync(const UObject* WorldContextObject, const FString& Slot)
{
	UKzSaveAsyncAction* Action = NewObject<UKzSaveAsyncAction>();
	Action->WorldContext = WorldContextObject;
	Action->TargetSlot = Slot;
	Action->bLoad = true;
	Action->RegisterWithGameInstance(WorldContextObject);
	return Action;
}

void UKzSaveAsyncAction::Activate()
{
	UKzSaveSubsystem* Subsystem = UKzSaveSubsystem::Get(WorldContext.Get());
	if (!Subsystem)
	{
		Finish(false);
		return;
	}

	auto OnDone = [WeakThis = TWeakObjectPtr<ThisClass>(this)](bool bSuccess)
	{
		if (UKzSaveAsyncAction* This = WeakThis.Get())
		{
			This->Finish(bSuccess);
		}
	};

	if (bLoad)
	{
		Subsystem->StartLoad(TargetSlot, OnDone);
	}
	else
	{
		Subsystem->StartSave(TargetSlot, SaveLabel, bIsAutosave, OnDone);
	}
}

void UKzSaveAsyncAction::Finish(bool bSuccess)
{
	(bSuccess ? OnCompleted : OnFailed).Broadcast();
	SetReadyToDestroy();
}