// Copyright 2026 kirzo

#include "Save/KzSaveDebuggerCategory.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "Checkpoint/KzCheckpointSubsystem.h"
#include "Save/KzSaveComponent.h"
#include "Save/KzSaveGame.h"
#include "Save/KzSaveSubsystem.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
	/** Lines of components before the rest are only counted. */
	constexpr int32 MaxComponents = 20;

	const TCHAR* GetIdentityName(EKzSaveIdentity Identity)
	{
		switch (Identity)
		{
		case EKzSaveIdentity::Named: return TEXT("named");
		case EKzSaveIdentity::Spawned: return TEXT("spawned");
		default: return TEXT("placed");
		}
	}
}

FKzSaveDebuggerCategory::FKzSaveDebuggerCategory()
{
	bShowOnlyWithDebugActor = false;
}

TSharedRef<FGameplayDebuggerCategory> FKzSaveDebuggerCategory::MakeInstance()
{
	return MakeShareable(new FKzSaveDebuggerCategory());
}

void FKzSaveDebuggerCategory::DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext)
{
	UWorld* World = CanvasContext.World.Get();
	UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(World);
	const UKzSaveGame* Game = Save ? Save->GetGame() : nullptr;
	if (!Game)
	{
		CanvasContext.Printf(TEXT("{red}No save subsystem."));
		return;
	}

	const FString Slot = Save->GetCurrentSlot();
	CanvasContext.Printf(TEXT("{green}Slot {white}%s%s"), Slot.IsEmpty() ? TEXT("none, a new game") : *Slot, Save->IsSaving() ? TEXT(" {yellow}saving") : TEXT(""));

	if (const UKzCheckpointSubsystem* Checkpoints = UKzCheckpointSubsystem::Get(World))
	{
		const FKzCheckpointSaveData& Current = Checkpoints->GetCurrent();
		if (Current.ID.IsValid())
		{
			CanvasContext.Printf(TEXT("{green}Checkpoint {white}%s {cyan}%s%s"), *Current.Label.ToString(), *Current.Map, Checkpoints->GetCurrentCheckpoint() ? TEXT("") : TEXT(", not loaded"));
		}
		else
		{
			CanvasContext.Printf(TEXT("{green}Checkpoint {white}none"));
		}
	}

	TArray<TPair<FName, UObject*>> Participants;
	Save->GetParticipants(Participants);
	TArray<FString> Names;
	for (const TPair<FName, UObject*>& Participant : Participants)
	{
		Names.Add(Participant.Key.ToString());
	}
	CanvasContext.Printf(TEXT("{green}Participants {white}%s"), *FString::Join(Names, TEXT(", ")));

	int32 Destroyed = 0;
	for (const TPair<FGuid, FKzActorSaveRecord>& Record : Game->Actors)
	{
		Destroyed += Record.Value.bDestroyed ? 1 : 0;
	}
	CanvasContext.Printf(TEXT("{green}Records {white}%d actors, %d of them destroyed"), Game->Actors.Num(), Destroyed);

	// Named over each actor too: green once restored.
	const TArray<TWeakObjectPtr<UKzSaveComponent>>& Components = Save->GetComponents();
	CanvasContext.Printf(TEXT("{green}Components {white}%d in the world"), Components.Num());
	for (int32 Index = 0; Index < Components.Num(); ++Index)
	{
		const UKzSaveComponent* Component = Components[Index].Get();
		const AActor* Owner = Component ? Component->GetOwner() : nullptr;
		if (!Owner)
		{
			continue;
		}

		if (Index < MaxComponents)
		{
			CanvasContext.Printf(TEXT("  {yellow}%s {white}%s%s%s"), *Owner->GetActorNameOrLabel(), GetIdentityName(Component->Identity),
				Component->bHasBeenRestored ? TEXT(", restored") : TEXT(""), Component->bForgotten ? TEXT(", forgotten") : TEXT(""));
		}
		DrawDebugString(World, Owner->GetActorLocation(), Owner->GetActorNameOrLabel(), nullptr, Component->bHasBeenRestored ? FColor::Green : FColor::Yellow, 0.0f);
	}
	if (Components.Num() > MaxComponents)
	{
		CanvasContext.Printf(TEXT("  {white}and %d more"), Components.Num() - MaxComponents);
	}
}
#endif