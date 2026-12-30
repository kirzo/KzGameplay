// Copyright 2026 kirzo

#include "Levels/KzLevelScriptables.h"
#include "Levels/KzLevelGate.h"

void UScriptableTask_CrossGate::BeginTask()
{
	if (Gate)
	{
		Gate->Cross();
	}
	Finish();
}

#if WITH_EDITOR
FText UScriptableTask_CrossGate::GetDisplayTitle() const
{
	FString Name;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(ThisClass, Gate), Name))
	{
		Name = Gate ? Gate->GetActorLabel() : TEXT("None");
	}
	return FText::Format(INVTEXT("Cross {0}"), FText::FromString(Name));
}
#endif