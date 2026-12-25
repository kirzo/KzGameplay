// Copyright 2026 kirzo

#include "ScriptableTask_StartInteractiveDialogue.h"
#include "KzInteractiveDialogue.h"

void UScriptableTask_StartInteractiveDialogue::BeginTask()
{
	if (Dialogue)
	{
		Dialogue->Start(Player);
	}
	else
	{
		UE_LOG(LogScriptableTask, Warning, TEXT("Start Interactive Dialogue: no dialogue to start."));
	}
	Finish();
}

#if WITH_EDITOR
FText UScriptableTask_StartInteractiveDialogue::GetDisplayTitle() const
{
	FString DialogueName;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(UScriptableTask_StartInteractiveDialogue, Dialogue), DialogueName))
	{
		DialogueName = Dialogue ? Dialogue->GetActorLabel() : TEXT("None");
	}
	return FText::Format(INVTEXT("Start {0}"), FText::FromString(DialogueName));
}
#endif