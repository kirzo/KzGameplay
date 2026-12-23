// Copyright 2026 kirzo

#include "Encounter/ScriptableTask_StartEncounter.h"
#include "Encounter/KzEncounterComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

void UScriptableTask_StartEncounter::BeginTask()
{
	if (UKzEncounterComponent* Component = Encounter ? Encounter->FindComponentByClass<UKzEncounterComponent>() : nullptr)
	{
		Component->Start(Target ? Target.Get() : UGameplayStatics::GetPlayerPawn(this, 0));
	}
	else
	{
		UE_LOG(LogScriptableTask, Warning, TEXT("Start Encounter: %s has no Encounter Component."), *GetNameSafe(Encounter));
	}
	Finish();
}

#if WITH_EDITOR
FText UScriptableTask_StartEncounter::GetDisplayTitle() const
{
	FString EncounterName;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(UScriptableTask_StartEncounter, Encounter), EncounterName))
	{
		EncounterName = Encounter ? Encounter->GetActorLabel() : TEXT("None");
	}
	return FText::Format(INVTEXT("Start {0}"), FText::FromString(EncounterName));
}
#endif