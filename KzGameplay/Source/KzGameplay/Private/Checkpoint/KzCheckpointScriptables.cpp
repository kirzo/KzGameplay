// Copyright 2026 kirzo

#include "Checkpoint/KzCheckpointScriptables.h"
#include "Checkpoint/KzCheckpoint.h"
#include "Checkpoint/KzCheckpointSubsystem.h"

void UScriptableTask_ActivateCheckpoint::BeginTask()
{
	if (Checkpoint)
	{
		Checkpoint->Activate();
	}
	Finish();
}

void UScriptableTask_RestartFromCheckpoint::BeginTask()
{
	if (UKzCheckpointSubsystem* Checkpoints = UKzCheckpointSubsystem::Get(this))
	{
		Checkpoints->RestartFromCheckpoint();
	}
	Finish();
}

void UScriptableTask_TravelToCheckpoint::BeginTask()
{
	if (UKzCheckpointSubsystem* Checkpoints = UKzCheckpointSubsystem::Get(this))
	{
		Checkpoints->TravelToCheckpoint(Checkpoint, bApplyDevFacts);
	}
	Finish();
}

bool UScriptableCondition_IsCurrentCheckpoint::Evaluate_Implementation() const
{
	const UKzCheckpointSubsystem* Checkpoints = UKzCheckpointSubsystem::Get(this);
	return Checkpoints && Checkpoints->IsCurrentCheckpoint(Checkpoint);
}

#if WITH_EDITOR
FText UScriptableTask_ActivateCheckpoint::GetDisplayTitle() const
{
	FString Name;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(ThisClass, Checkpoint), Name))
	{
		Name = Checkpoint ? Checkpoint->GetActorLabel() : TEXT("None");
	}
	return FText::Format(INVTEXT("Activate Checkpoint {0}"), FText::FromString(Name));
}

FText UScriptableTask_TravelToCheckpoint::GetDisplayTitle() const
{
	FString Name;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(ThisClass, Checkpoint), Name))
	{
		Name = Checkpoint ? Checkpoint->GetActorLabel() : TEXT("None");
	}
	return FText::Format(bApplyDevFacts ? INVTEXT("Travel To Checkpoint {0} (Dev Facts)") : INVTEXT("Travel To Checkpoint {0}"), FText::FromString(Name));
}

FText UScriptableCondition_IsCurrentCheckpoint::GetDisplayTitle() const
{
	FString Name;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(ThisClass, Checkpoint), Name))
	{
		Name = Checkpoint ? Checkpoint->GetActorLabel() : TEXT("None");
	}
	return FText::Format(INVTEXT("{0} Is Current Checkpoint"), FText::FromString(Name));
}
#endif