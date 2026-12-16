// Copyright 2026 kirzo

#include "Characters/ScriptableTask_LookAt.h"
#include "Characters/KzLookAtComponent.h"

void UScriptableTask_LookAt::BeginTask()
{
	UKzLookAtComponent* LookAt = Actor ? Actor->FindComponentByClass<UKzLookAtComponent>() : nullptr;
	if (!LookAt)
	{
		Finish();
		return;
	}

	AppliedTo = LookAt;
	LookAt->AddLookAt(this, Target, Socket, Priority);
}

void UScriptableTask_LookAt::StopTask()
{
	if (UKzLookAtComponent* LookAt = AppliedTo.Get())
	{
		LookAt->RemoveLookAt(this);
	}
	AppliedTo.Reset();
}