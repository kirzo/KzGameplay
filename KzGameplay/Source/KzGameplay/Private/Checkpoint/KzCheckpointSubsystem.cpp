// Copyright 2026 kirzo

#include "Checkpoint/KzCheckpointSubsystem.h"
#include "Checkpoint/KzCheckpoint.h"
#include "Checkpoint/KzCheckpointSettings.h"
#include "Cinematics/KzCinematicSubsystem.h"
#include "Facts/KzFactSubsystem.h"
#include "Save/KzSaveGame.h"
#include "Save/KzSaveSubsystem.h"
#include "Serialization/KzSerializationLibrary.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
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
	FString Describe(const AKzCheckpoint* Checkpoint)
	{
		return Checkpoint->Label.IsEmpty() ? Checkpoint->GetActorNameOrLabel() : Checkpoint->Label.ToString();
	}

	void ListCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const UKzCheckpointSubsystem* Subsystem = UKzCheckpointSubsystem::Get(World);
		const TArray<AKzCheckpoint*> Checkpoints = UKzCheckpointSubsystem::GetCheckpoints(World);
		for (int32 Index = 0; Index < Checkpoints.Num(); ++Index)
		{
			Ar.Logf(TEXT("%d: %s%s"), Index, *Describe(Checkpoints[Index]),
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
		AKzCheckpoint* const* Found = Checkpoints.FindByPredicate([&Name](const AKzCheckpoint* Checkpoint) { return Describe(Checkpoint) == Name; });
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
	FAutoConsoleCommandWithWorldArgsAndOutputDevice GoConsoleCommand(TEXT("kz.Checkpoint.Go"), TEXT("Starts a new game at a checkpoint loaded, with its Dev Facts. kz.Checkpoint.Go <label|index>"), FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&GoCommand));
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
	Data.Transform = Checkpoint.GetActorTransform();
	Data.Label = Checkpoint.Label;
	return Data;
}

AActor* UKzCheckpointSubsystem::ChoosePlayerStart(AController* Player)
{
	UWorld* World = Player ? Player->GetWorld() : nullptr;
	if (!World || !Current.ID.IsValid() || Current.Map != UKzSaveSubsystem::GetMapName(World))
	{
		return nullptr;
	}

	if (AKzCheckpoint* Checkpoint = GetCurrentCheckpoint())
	{
		return Checkpoint;
	}

	// Not loaded yet, as in a World Partition cell away from the start.
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ATargetPoint* Point = World->SpawnActor<ATargetPoint>(Current.Transform.GetLocation(), Current.Transform.Rotator(), Params);
	TempStart = Point;
	return Point;
}

void UKzCheckpointSubsystem::SetCurrentCheckpoint(AKzCheckpoint* Checkpoint)
{
	if (Checkpoint)
	{
		Current = MakeData(*Checkpoint);
		UE_LOG(LogKzCheckpoint, Log, TEXT("Current checkpoint: %s."), *Describe(Checkpoint));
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

void UKzCheckpointSubsystem::TravelToCheckpoint(AKzCheckpoint* Checkpoint, bool bApplyDevFacts)
{
	if (!Checkpoint)
	{
		return;
	}

	const FKzCheckpointSaveData Target = MakeData(*Checkpoint);
	const TWeakObjectPtr<const UKzFactPreset> DevFacts = bApplyDevFacts ? Checkpoint->DevFacts.Get() : nullptr;
	Restart(FString::Printf(TEXT("Travel to %s"), *Describe(Checkpoint)), [this, Target, bApplyDevFacts, DevFacts](TFunction<void(bool)> Done)
	{
		if (bApplyDevFacts)
		{
			UWorld* World = GetGameInstance()->GetWorld();
			if (UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(World))
			{
				Save->NewGame();
			}
			if (UKzFactSubsystem* Facts = UKzFactSubsystem::Get(World); Facts && DevFacts.IsValid())
			{
				Facts->ApplyFactPreset(DevFacts.Get(), this);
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
	if (APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController())
	{
		UKzCinematicSubsystem::PushCinematicMode(Player, this, FKzCinematicSettings());
		if (Player->PlayerCameraManager)
		{
			Player->PlayerCameraManager->StartCameraFade(0.0f, 1.0f, FMath::Max(Settings->FadeOutTime, 0.01f), Settings->FadeColor, Settings->bFadeAudio, true);
		}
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
			APlayerController* Player = This->GetGameInstance()->GetFirstLocalPlayerController();
			This->Finish(Player, Player ? Player->GetPawn() : nullptr);
		});
		return false;
	}), Settings->FadeOutTime);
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
	UGameplayStatics::OpenLevel(World, FName(*Map));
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
	if (APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController(World))
	{
		UKzCinematicSubsystem::PushCinematicMode(Player, this, FKzCinematicSettings());
		if (Player->PlayerCameraManager)
		{
			Player->PlayerCameraManager->SetManualCameraFade(1.0f, Settings->FadeColor, Settings->bFadeAudio);
		}
	}

	Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickStreaming));
}

bool UKzCheckpointSubsystem::TickStreaming(float DeltaTime)
{
	UWorld* World = GetGameInstance()->GetWorld();
	APlayerController* Player = GetGameInstance()->GetFirstLocalPlayerController(World);
	APawn* Pawn = Player ? Player->GetPawn() : nullptr;

	// Still, so it doesn't fall through ground that isn't there yet.
	UPawnMovementComponent* Movement = Pawn ? Pawn->GetMovementComponent() : nullptr;
	if (Movement && !FrozenMovement.IsValid())
	{
		Movement->StopMovementImmediately();
		Movement->Deactivate();
		FrozenMovement = Movement;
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
	Finish(Player, Pawn);
	return false;
}

void UKzCheckpointSubsystem::Finish(APlayerController* Player, APawn* Pawn)
{
	if (UPawnMovementComponent* Movement = FrozenMovement.Get())
	{
		Movement->Activate();
	}
	FrozenMovement.Reset();

	if (AActor* Point = TempStart.Get())
	{
		Point->Destroy();
	}
	TempStart.Reset();

	if (AKzCheckpoint* Checkpoint = Pawn && Step == EStep::Streaming ? GetCurrentCheckpoint() : nullptr)
	{
		Checkpoint->RunRespawnAction(Pawn);
	}

	if (Player)
	{
		const UKzCheckpointSettings* Settings = UKzCheckpointSettings::Get();
		if (Player->PlayerCameraManager)
		{
			Player->PlayerCameraManager->StartCameraFade(1.0f, 0.0f, FMath::Max(Settings->FadeInTime, 0.01f), Settings->FadeColor, Settings->bFadeAudio, false);
		}
		UKzCinematicSubsystem::RemoveCinematicMode(Player, this);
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