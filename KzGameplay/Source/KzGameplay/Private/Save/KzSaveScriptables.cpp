// Copyright 2026 kirzo

#include "Save/KzSaveScriptables.h"
#include "Save/KzSaveSubsystem.h"

void UScriptableTask_SaveGame::BeginTask()
{
	UKzSaveSubsystem* Subsystem = UKzSaveSubsystem::Get(this);
	if (!Subsystem)
	{
		Finish();
		return;
	}

	Subsystem->StartSave(Slot, Label, bAutosave, [WeakThis = TWeakObjectPtr<ThisClass>(this)](bool bSuccess)
	{
		if (UScriptableTask_SaveGame* This = WeakThis.Get(); This && This->HasBegun())
		{
			This->Finish();
		}
	});
}

void UScriptableTask_ForgetSaveGroup::BeginTask()
{
	if (UKzSaveSubsystem* Subsystem = UKzSaveSubsystem::Get(this))
	{
		Subsystem->ForgetSaveGroup(Group);
	}
	Finish();
}

#if WITH_EDITOR
FText UScriptableTask_SaveGame::GetDisplayTitle() const
{
	return bAutosave ? INVTEXT("Autosave") : FText::Format(INVTEXT("Save Game in {0}"), FText::FromString(Slot));
}

FText UScriptableTask_ForgetSaveGroup::GetDisplayTitle() const
{
	return FText::Format(INVTEXT("Forget Save Group {0}"), Group.IsValid() ? FText::FromName(Group.GetTagName()) : INVTEXT("(none)"));
}
#endif