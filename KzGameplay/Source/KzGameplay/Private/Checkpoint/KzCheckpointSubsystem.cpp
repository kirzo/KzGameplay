// Copyright 2026 kirzo

#include "Checkpoint/KzCheckpointSubsystem.h"
#include "Checkpoint/KzCheckpoint.h"
#include "Checkpoint/KzCheckpointGraph.h"
#include "Checkpoint/KzCheckpointSettings.h"
#include "Cinematics/KzCinematicSubsystem.h"
#include "Facts/KzFactSubsystem.h"
#include "Levels/KzLevelGraph.h"
#include "Levels/KzLevelSubsystem.h"
#include "Save/KzSaveGame.h"
#include "Save/KzSaveSubsystem.h"
#include "Serialization/KzSerializationLibrary.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

DEFINE_LOG_CATEGORY(LogKzCheckpoint);

namespace
{
	void ListCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const UKzCheckpointSubsystem* Subsystem = UKzCheckpointSubsystem::Get(World);
		const TArray<AKzCheckpoint*> Checkpoints = UKzCheckpointSubsystem::GetCheckpoints(World);
		for (int32 Index = 0; Index < Checkpoints.Num(); ++Index)
		{
			Ar.Logf(TEXT("%d: %s%s"), Index, *Checkpoints[Index]->Describe(),
				Subsystem && Subsystem->IsCurrentCheckpoint(Checkpoints[Index]) ? TEXT(", current") : TEXT(""));
		}
		Ar.Logf(TEXT("%d checkpoints loaded."), Checkpoints.Num());
	}

	void GoCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		UKzCheckpointSubsystem* Subsystem = UKzCheckpointSubsystem::Get(World);
		if (!Subsystem || Args.IsEmpty())
		{
			Ar.Logf(TEXT("kz.Checkpoint.Go <label|index>"));
			return;
		}

		const FString Name = FString::Join(Args, TEXT(" "));
		const TArray<AKzCheckpoint*> Checkpoints = UKzCheckpointSubsystem::GetCheckpoints(World);
		AKzCheckpoint* const* Found = Checkpoints.FindByPredicate([&Name](const AKzCheckpoint* Checkpoint) { return Checkpoint->Describe() == Name; });
		if (!Found && Name.IsNumeric() && Checkpoints.IsValidIndex(FCString::Atoi(*Name)))
		{
			Found = &Checkpoints[FCString::Atoi(*Name)];
		}

		if (Found)
		{
			Subsystem->TravelToCheckpoint(*Found, true);
		}
		else
		{
			Ar.Logf(TEXT("No checkpoint %s loaded: kz.Checkpoint.List shows them."), *Name);
		}
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice ListConsoleCommand(TEXT("kz.Checkpoint.List"), TEXT("Lists the checkpoints loaded, with their index."), FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ListCommand));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice GoConsoleCommand(TEXT("kz.Checkpoint.Go"), TEXT("Starts a new game at a checkpoint loaded, with the Facts of its checkpoint and of those before it. kz.Checkpoint.Go <label|index>"), FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&GoCommand));
}

UKzCheckpointSubsystem* UKzCheckpointSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UKzCheckpointSubsystem>() : nullptr;
}

void UKzCheckpointSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMap);
}

void UKzCheckpointSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(Ticker);

	Super::Deinitialize();
}

TArray<AKzCheckpoint*> UKzCheckpointSubsystem::GetCheckpoints(const UWorld* World)
{
	TArray<AKzCheckpoint*> Checkpoints;
	if (World)
	{
		for (TActorIterator<AKzCheckpoint> It(World); It; ++It)
		{
			Checkpoints.Add(*It);
		}
	}
	return Checkpoints;
}

FKzCheckpointSaveData UKzCheckpointSubsystem::MakeData(const AKzCheckpoint& Checkpoint)
{
	FKzCheckpointSaveData Data;
	Data.ID = Checkpoint.GetCheckpointID();
	Data.Map = UKzSaveSubsystem::GetMapName(Checkpoint.GetWorld());
	const UKzLevelSubsystem* Levels = UKzLevelSubsystem::Get(&Checkpoint);
	if (const FKzLevelNode* Level = Levels && Levels->GetGraph() ? Levels->GetGraph()->FindLevelByMap(UKzSaveSubsystem::GetMapName(Checkpoint.GetLevel())) : nullptr)
	{
		Data.Level = Level->ID;
	}
	Data.Transform = Checkpoint.GetActorTransform();
	Data.Label = Checkpoint.GetPlaceName();
	return Data;
}

FGuid UKzCheckpointSubsystem::GetCurrentLevel(const UWorld* World) const
{
	return Current.ID.IsValid() && Current.Map == UKzSaveSubsystem::GetMapName(World) ? Current.Level : FGuid();
}

AActor* UKzCheckpointSubsystem::ChoosePlayerStart(AController* Player)
{
	UWorld* World = Player ? Player->GetWorld() : nullptr;
	if (!World || !Current.ID.IsValid() || Current.Map != UKzSaveSubsystem::GetMapName(World))
	{
		return nullptr;
	}

	// While one logs in, its controller isn't its local player's yet: it goes after those already in
	const APlayerController* Controller = Cast<APlayerController>(Player);
	const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	const int32 Slot = LocalPlayer ? GetGameInstance()->GetLocalPlayers().IndexOfByKey(LocalPlayer) : Controller ? GetPlayers().Num() : 0;
	AKzCheckpoint* Checkpoint = GetCurrentCheckpoint();
	if (Checkpoint && Slot <= 0)
	{
		return Checkpoint;
	}

	// The levels of a graph load before the players: not in one of them, it is gone from the game.
	if (!Checkpoint && UKzLevelSubsystem::Get(World))
	{
		return nullptr;
	}

	// Beside the first player, or not loaded yet, as in a World Partition cell away from the start.
	const FTransform Spot = Checkpoint ? Checkpoint->GetPlayerSpot(Slot) : Current.Transform;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATargetPoint* Point = World->SpawnActor<ATargetPoint>(Spot.GetLocation(), Spot.Rotator(), Params);
	if (Point)
	{
		// The player spawns at it right away.
		Point->SetLifeSpan(1.0f);
	}
	return Point;
}

void UKzCheckpointSubsystem::SetCurrentCheckpoint(AKzCheckpoint* Checkpoint)
{
	if (Checkpoint)
	{
		Current = MakeData(*Checkpoint);
		UE_LOG(LogKzCheckpoint, Log, TEXT("Current checkpoint: %s."), *Checkpoint->Describe());
	}
}

AKzCheckpoint* UKzCheckpointSubsystem::GetCurrentCheckpoint() const
{
	if (Current.ID.IsValid())
	{
		for (AKzCheckpoint* Checkpoint : GetCheckpoints(GetGameInstance()->GetWorld()))
		{
			if (Checkpoint->GetCheckpointID() == Current.ID)
			{
				return Checkpoint;
			}
		}
	}
	return nullptr;
}

bool UKzCheckpointSubsystem::IsCurrentCheckpoint(const AKzCheckpoint* Checkpoint) const
{
	return Checkpoint && Current.ID.IsValid() && Checkpoint->GetCheckpointID() == Current.ID;
}

void UKzCheckpointSubsystem::RestartFromCheckpoint()
{
	Restart(TEXT("Restart from the checkpoint"), [this](TFunction<void(bool)> Done)
	{
		if (UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(GetGameInstance()->GetWorld()))
		{
			Save->RevertToLastSave();
		}
		Done(true);
	});
}

void UKzCheckpointSubsystem::ContinueGame(const FString& Slot)
{
	Restart(FString::Printf(TEXT("Continue %s"), *Slot), [this, Slot](TFunction<void(bool)> Done)
	{
		if (UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(GetGameInstance()->GetWorld()))
		{
			Save->StartLoad(Slot, MoveTemp(Done));
		}
		else
		{
			Done(false);
		}
	});
}

void UKzCheckpointSubsystem::TravelToCheckpoint(AKzCheckpoint* Checkpoint, bool bNewGame)
{
	if (!Checkpoint)
	{
		return;
	}

	const FKzCheckpointSaveData Target = MakeData(*Checkpoint);
	FKzFactSet StoryFacts;
	StoryFacts.Mode = EKzFactSetMode::Raise;
	if (const UKzCheckpointGraph* Graph = bNewGame ? UKzCheckpointGraph::Get() : nullptr)
	{
		Graph->GatherFacts(Target.ID, true, StoryFacts.Facts);
	}

	Restart(FString::Printf(TEXT("Travel to %s"), *Checkpoint->Describe()), [this, Target, bNewGame, StoryFacts](TFunction<void(bool)> Done)
	{
		if (bNewGame)
		{
			UWorld* World = GetGameInstance()->GetWorld();
			if (UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(World))
			{
				Save->NewGame();
			}
			if (UKzFactSubsystem* Facts = UKzFactSubsystem::Get(World))
			{
				Facts->ApplyFactSet(StoryFacts, this);
			}
		}
		Current = Target;
		Done(true);
	});
}

void UKzCheckpointSubsystem::Restart(const FString& What, TFunction<void(TFunction<void(bool)>)>&& Prepare)
{
	if (Step != EStep::None)
	{
		UE_LOG(LogKzCheckpoint, Warning, TEXT("%s ignored: already on the way to a checkpoint."), *What);
		return;
	}

	UE_LOG(LogKzCheckpoint, Log, TEXT("%s."), *What);
	Step = EStep::FadingOut;
	OnRestartStarted.Broadcast();

	const UKzCheckpointSettings* Settings = UKzCheckpointSettings::Get();
	const TArray<APlayerController*> Players = GetPlayers();
	for (APlayerController* Player : Players)
	{
		UKzCinematicSubsystem::PushCinematicMode(Player, this, FKzCinematicSettings());
	}
	if (!Players.IsEmpty() && Players[0]->PlayerCameraManager)
	{
		Players[0]->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, FMath::Max(Settings->FadeOutTime, 0.01f), Settings->FadeColor, Settings->bFadeAudio, true);
	}

	// Real time, so a paused or slowed game doesn't hold it.
	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, Prepare = MoveTemp(Prepare)](float)
	{
		Ticker.Reset();
		Step = EStep::Preparing;
		Prepare([WeakThis = TWeakObjectPtr<ThisClass>(this)](bool bSuccess)
		{
			UKzCheckpointSubsystem* This = WeakThis.Get();
			if (!This)
			{
				return;
			}

			if (bSuccess)
			{
				This->OpenMap();
				return;
			}

			UE_LOG(LogKzCheckpoint, Warning, TEXT("The game couldn't be made ready: staying here."));
			This->Finish();
		});
		return false;
	}), Settings->FadeOutTime);
}

TArray<APlayerController*> UKzCheckpointSubsystem::GetPlayers() const
{
	TArray<APlayerController*> Players;
	const UWorld* World = GetGameInstance()->GetWorld();
	for (const ULocalPlayer* LocalPlayer : GetGameInstance()->GetLocalPlayers())
	{
		if (APlayerController* Player = LocalPlayer ? LocalPlayer->GetPlayerController(World) : nullptr)
		{
			Players.Add(Player);
		}
	}
	return Players;
}

void UKzCheckpointSubsystem::OpenMap()
{
	UWorld* World = GetGameInstance()->GetWorld();
	FString Map = Current.Map;
	if (Map.IsEmpty())
	{
		const UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(World);
		const UKzSaveGame* Game = Save ? Save->GetGame() : nullptr;
		Map = Game && !Game->MapName.IsEmpty() ? Game->MapName : UKzSaveSubsystem::GetMapName(World);
	}

	UE_LOG(LogKzCheckpoint, Log, TEXT("Opening %s."), *Map);
	Step = EStep::Loading;

	// Without a checkpoint, where it started: in the editor, that can be any level of the Level Graph
	UGameplayStatics::OpenLevel(World, FName(*Map), true, Current.ID.IsValid() ? FString() : UKzLevelSubsystem::GetStartOption(*World));
}

void UKzCheckpointSubsystem::HandlePostLoadMap(UWorld* World)
{
	if (Step != EStep::Loading || !World || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	Step = EStep::Streaming;
	StreamingStart = FPlatformTime::Seconds();

	// Black from the first frame.
	const UKzCheckpointSettings* Settings = UKzCheckpointSettings::Get();
	const TArray<APlayerController*> Players = GetPlayers();
	for (APlayerController* Player : Players)
	{
		UKzCinematicSubsystem::PushCinematicMode(Player, this, FKzCinematicSettings());
	}
	if (!Players.IsEmpty() && Players[0]->PlayerCameraManager)
	{
		Players[0]->PlayerCameraManager->SetManualCameraFade(1.0f, Settings->FadeColor, Settings->bFadeAudio);
	}

	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickStreaming));
}

bool UKzCheckpointSubsystem::TickStreaming(float DeltaTime)
{
	UWorld* World = GetGameInstance()->GetWorld();
	const TArray<APlayerController*> Players = GetPlayers();
	const APawn* Pawn = Players.IsEmpty() ? nullptr : Players[0]->GetPawn();

	// Still, so no one falls through ground that isn't there yet.
	for (const APlayerController* Player : Players)
	{
		UPawnMovementComponent* Movement = Player->GetPawn() ? Player->GetPawn()->GetMovementComponent() : nullptr;
		if (Movement && Movement->IsActive())
		{
			Movement->StopMovementImmediately();
			Movement->Deactivate();
			Frozen.Add(Movement);
		}
	}

	const UWorldPartitionSubsystem* Partition = World ? World->GetSubsystem<UWorldPartitionSubsystem>() : nullptr;
	const bool bStreamed = !Partition || Partition->IsStreamingCompleted();
	const float MaxWait = UKzCheckpointSettings::Get()->MaxStreamingWait;
	const bool bTimedOut = FPlatformTime::Seconds() - StreamingStart > MaxWait;
	if (!(Pawn && bStreamed) && !bTimedOut)
	{
		return true;
	}

	if (!Pawn || !bStreamed)
	{
		UE_LOG(LogKzCheckpoint, Warning, TEXT("Still %s after %.0f s: going on."), Pawn ? TEXT("streaming") : TEXT("without a pawn"), MaxWait);
	}

	Ticker.Reset();
	Finish();
	return false;
}

void UKzCheckpointSubsystem::Finish()
{
	for (const TWeakObjectPtr<UPawnMovementComponent>& Movement : Frozen)
	{
		if (Movement.IsValid())
		{
			Movement->Activate();
		}
	}
	Frozen.Reset();

	const TArray<APlayerController*> Players = GetPlayers();
	AKzCheckpoint* Checkpoint = Step == EStep::Streaming ? GetCurrentCheckpoint() : nullptr;
	for (APlayerController* Player : Players)
	{
		if (Checkpoint && Player->GetPawn())
		{
			Checkpoint->RunRespawnAction(Player->GetPawn());
		}
		UKzCinematicSubsystem::RemoveCinematicMode(Player, this);
	}

	if (!Players.IsEmpty() && Players[0]->PlayerCameraManager)
	{
		const UKzCheckpointSettings* Settings = UKzCheckpointSettings::Get();
		Players[0]->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, FMath::Max(Settings->FadeInTime, 0.01f), Settings->FadeColor, Settings->bFadeAudio, false);
	}

	Step = EStep::None;
	UE_LOG(LogKzCheckpoint, Log, TEXT("Back in control."));
	OnRestartFinished.Broadcast();
}

bool UKzCheckpointSubsystem::SaveState(EKzSaveScope Scope, FKzSerializedData& OutData)
{
	if (Scope != EKzSaveScope::Game || !Current.ID.IsValid())
	{
		return false;
	}
	OutData = UKzSerializationLibrary::SerializeStruct(Current);
	return true;
}

void UKzCheckpointSubsystem::LoadState(EKzSaveScope Scope, FKzSerializedData& Data, int32 SaveVersion)
{
	if (Scope == EKzSaveScope::Game)
	{
		Current = FKzCheckpointSaveData();
		UKzSerializationLibrary::DeserializeStruct(Current, Data);
	}
}

void UKzCheckpointSubsystem::ResetState(EKzSaveScope Scope)
{
	if (Scope == EKzSaveScope::Game)
	{
		Current = FKzCheckpointSaveData();
	}
}