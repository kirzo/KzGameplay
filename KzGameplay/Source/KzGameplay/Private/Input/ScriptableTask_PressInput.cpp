// Copyright 2026 kirzo

#include "Input/ScriptableTask_PressInput.h"
#include "GameFramework/Actor.h"

UScriptableTask_PressInput::UScriptableTask_PressInput()
{
	bCanEverTick = true;
}

void UScriptableTask_PressInput::BeginTask()
{
	if (!Presses.Begin(Actor, GetSettings()) || Presses.IsDone(GetSettings()))
	{
		Finish();
	}
}

void UScriptableTask_PressInput::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	Presses.Update(Actor, GetSettings());
	if (Presses.IsDone(GetSettings()))
	{
		Finish();
	}
}

void UScriptableTask_PressInput::StopTask()
{
	Presses.End(Actor, GetSettings());
}

void UScriptableTask_PressInput::ResetTask()
{
	Presses.End(Actor, GetSettings());
}

#if WITH_EDITOR
FText UScriptableTask_PressInput::GetDisplayTitle() const
{
	return Inputs.IsEmpty() ? INVTEXT("Press Input") : FText::FromString(FKzInputPresses::Describe({ Inputs, NextWhen, bLoop, bHoldLast }));
}
#endif