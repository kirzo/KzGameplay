// Copyright 2026 kirzo

#include "Save/KzSaveSubsystem.h"
#include "Save/KzSaveComponent.h"
#include "Save/KzSaveGame.h"
#include "Save/KzSaveSettings.h"
#include "Checkpoint/KzCheckpointSubsystem.h"
#include "Equipment/KzEquipmentComponent.h"
#include "Items/KzItemComponent.h"
#include "Levels/KzLevelSubsystem.h"
#include "Kismet/KzAppLibrary.h"

#include "Algo/AnyOf.h"
#include "Async/Async.h"
#include "CommonRenderResources.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/OnlineReplStructs.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PlatformFeatures.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RendererInterface.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "SaveGameSystem.h"
#include "ScreenPass.h"
#include "Tasks/Task.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY(LogKzSave);

/** A thumbnail on its way back from the GPU. Size and Quality are set before it is shared; only the render thread touches Readback. */
struct FKzThumbnailCapture
{
	FIntPoint Size;
	int32 Quality = 0;
	TUniquePtr<FRHIGPUTextureReadback> Readback;
};

namespace
{
	const TCHAR* HeaderSuffix = TEXT("_Header");
	const TCHAR* BackupSuffix = TEXT(".bak");
	const FName GameInstanceKey(TEXT("GameInstance"));

	/** How long a save waits for its thumbnail; a viewport that doesn't draw, such as a minimized window, never gives it. */
	constexpr float ThumbnailTimeoutSeconds = 1.0f;

	/** Halves Input while it stays at least Size, then draws it at Size: each bilinear tap averages a 2x2 block, so no pixel is skipped. */
	FRDGTextureRef AddThumbnailPasses(FRDGBuilder& GraphBuilder, FRDGTextureRef Input, FIntPoint InputSize, FIntPoint Size)
	{
		const ETextureCreateFlags Flags = TexCreate_RenderTargetable | TexCreate_ShaderResource | (Input->Desc.Flags & TexCreate_SRGB);
		const TShaderMapRef<FCopyRectPS> PixelShader(GetGlobalShaderMap(GMaxRHIFeatureLevel));

		FIntRect InputRect(FIntPoint::ZeroValue, InputSize);
		for (;;)
		{
			const FIntPoint Half = InputRect.Size() / 2;
			const bool bLast = Half.X < Size.X || Half.Y < Size.Y;
			const FIntPoint OutputSize = bLast ? Size : Half;

			FRDGTextureRef Output = GraphBuilder.CreateTexture(FRDGTextureDesc::Create2D(OutputSize, PF_B8G8R8A8, FClearValueBinding::None, Flags), TEXT("KzSaveThumbnail"));
			FCopyRectPS::FParameters* Parameters = GraphBuilder.AllocParameters<FCopyRectPS::FParameters>();
			Parameters->InputTexture = Input;
			Parameters->InputSampler = TStaticSamplerState<SF_Bilinear>::GetRHI();
			Parameters->RenderTargets[0] = FRenderTargetBinding(Output, ERenderTargetLoadAction::ENoAction);
			AddDrawScreenPass(GraphBuilder, RDG_EVENT_NAME("KzSaveThumbnail"), FScreenPassViewInfo(), FScreenPassTextureViewport(Output),
				FScreenPassTextureViewport(Input->Desc.Extent, InputRect), PixelShader, Parameters);

			if (bLast)
			{
				return Output;
			}
			Input = Output;
			InputRect = FIntRect(FIntPoint::ZeroValue, OutputSize);
		}
	}

	ISaveGameSystem* GetSaveSystem()
	{
		return IPlatformFeaturesModule::Get().GetSaveGameSystem();
	}

	template <typename T>
	T* FromBytes(const TArray<uint8>& Bytes)
	{
		return Bytes.IsEmpty() ? nullptr : Cast<T>(UGameplayStatics::LoadGameFromMemory(Bytes));
	}

	TArray<uint8> ToBytes(USaveGame* Object)
	{
		TArray<uint8> Bytes;
		UGameplayStatics::SaveGameToMemory(Object, Bytes);
		return Bytes;
	}

	bool SavesActor(const UKzSaveComponent& SaveComponent)
	{
		return SaveComponent.SaveTarget != EKzSaveTarget::SpecificComponents;
	}

	/** The components of its owner that SaveComponent saves. */
	TArray<UActorComponent*> GetSavedComponents(UKzSaveComponent& SaveComponent)
	{
		TArray<UActorComponent*> Saved;
		if (SaveComponent.SaveTarget == EKzSaveTarget::ActorOnly)
		{
			return Saved;
		}

		SaveComponent.GetOwner()->GetComponents(Saved);
		Saved.RemoveAllSwap([&SaveComponent](const UActorComponent* Component)
		{
			return Component == &SaveComponent || (SaveComponent.SaveTarget == EKzSaveTarget::SpecificComponents
				&& !Algo::AnyOf(SaveComponent.ComponentsToSave, [Component](const FKzComponentReference& Reference) { return Reference.ComponentName == Component->GetFName(); }));
		});
		return Saved;
	}

	/** Whether Equipment's owner keeps it in its saves. */
	bool IsSaved(const UKzEquipmentComponent* Equipment)
	{
		UKzSaveComponent* SaveComponent = Equipment ? Equipment->GetOwner()->FindComponentByClass<UKzSaveComponent>() : nullptr;
		return SaveComponent && SaveComponent->GetSaveID().IsValid() && GetSavedComponents(*SaveComponent).Contains(Equipment);
	}

	UKzSaveSubsystem* FromWorld(UWorld* World)
	{
		UKzSaveSubsystem* Subsystem = UKzSaveSubsystem::Get(World);
		if (!Subsystem)
		{
			UE_LOG(LogKzSave, Warning, TEXT("No game instance to save with."));
		}
		return Subsystem;
	}

	void SaveCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (UKzSaveSubsystem* Subsystem = FromWorld(World))
		{
			Subsystem->SaveGame(Args.IsEmpty() ? TEXT("Debug") : Args[0], Args.Num() > 1 ? FText::FromString(Args[1]) : FText::GetEmpty());
		}
	}

	void LoadCommand(const TArray<FString>& Args, UWorld* World)
	{
		UKzCheckpointSubsystem* Checkpoints = UKzCheckpointSubsystem::Get(World);
		if (Checkpoints && !Args.IsEmpty())
		{
			Checkpoints->ContinueGame(Args[0]);
		}
	}

	void ListCommand(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		if (UKzSaveSubsystem* Subsystem = FromWorld(World))
		{
			const TArray<UKzSaveHeader*> Headers = Subsystem->GetSaveSlots();
			for (const UKzSaveHeader* Header : Headers)
			{
				Ar.Logf(TEXT("%s: %s, %s, %s, %.0f min played%s"), *Header->SlotName, *Header->Label.ToString(), *Header->MapName,
					*Header->SaveTime.ToString(), Header->PlayTime / 60.0, Header->bIncompatible ? TEXT(", incompatible") : TEXT(""));
			}
			Ar.Logf(TEXT("%d slots."), Headers.Num());
		}
	}

	void DeleteCommand(const TArray<FString>& Args, UWorld* World)
	{
		UKzSaveSubsystem* Subsystem = FromWorld(World);
		if (Subsystem && !Args.IsEmpty())
		{
			Subsystem->DeleteSlot(Args[0]);
		}
	}

	void RevertCommand(const TArray<FString>& Args, UWorld* World)
	{
		if (UKzSaveSubsystem* Subsystem = FromWorld(World))
		{
			Subsystem->RevertToLastSave();
		}
	}

	FAutoConsoleCommandWithWorldAndArgs SaveConsoleCommand(TEXT("kz.Save.Save"), TEXT("Saves the game. kz.Save.Save [slot] [label]"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&SaveCommand));
	FAutoConsoleCommandWithWorldAndArgs LoadConsoleCommand(TEXT("kz.Save.Load"), TEXT("Loads a slot and continues it from its checkpoint, or from its map. kz.Save.Load <slot>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&LoadCommand));
	FAutoConsoleCommandWithWorldArgsAndOutputDevice ListConsoleCommand(TEXT("kz.Save.List"), TEXT("Lists the slots, newest first."), FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&ListCommand));
	FAutoConsoleCommandWithWorldAndArgs DeleteConsoleCommand(TEXT("kz.Save.Delete"), TEXT("Deletes a slot. kz.Save.Delete <slot>"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&DeleteCommand));
	FAutoConsoleCommandWithWorldAndArgs RevertConsoleCommand(TEXT("kz.Save.Revert"), TEXT("Goes back to the last game saved or loaded, without reloading the map."), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&RevertCommand));
}

UKzSaveSubsystem* UKzSaveSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UKzSaveSubsystem>() : nullptr;
}

FString UKzSaveSubsystem::GetMapName(const UWorld* World)
{
	return World ? UWorld::RemovePIEPrefix(World->GetPackage()->GetName()) : FString();
}

FString UKzSaveSubsystem::GetMapName(const ULevel* Level)
{
	if (!Level || Level->IsPersistentLevel() || Level->IsWorldPartitionRuntimeCell())
	{
		return GetMapName(Level ? Level->OwningWorld.Get() : nullptr);
	}

	// Loaded as an instance, its package has a name of its own
	const ULevelStreaming* Streaming = ULevelStreaming::FindStreamingLevel(Level);
	return UWorld::RemovePIEPrefix(Streaming && !Streaming->PackageNameToLoad.IsNone() ? Streaming->PackageNameToLoad.ToString() : Level->GetPackage()->GetName());
}

void UKzSaveSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Game = NewObject<UKzSaveGame>(this);
	Game->SaveVersion = UKzSaveSettings::Get()->SaveVersion;
	Profile = NewObject<UKzSaveGame>(this);
	PlayStart = FPlatformTime::Seconds();

	ProfileChangedHandle = IKzSaveParticipant::OnProfileChanged().AddUObject(this, &ThisClass::HandleProfileChanged);
	ActorsInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &ThisClass::HandleActorsInitialized);
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ThisClass::HandleLevelAdded);

	// The profile's folder is named after the player's platform id, so it waits for the player.
	UGameInstance* GameInstance = GetGameInstance();
	if (GameInstance->GetFirstGamePlayer())
	{
		LoadProfile();
	}
	else
	{
		LocalPlayerHandle = GameInstance->OnLocalPlayerAddedEvent.AddUObject(this, &ThisClass::HandleLocalPlayerAdded);
	}
}

void UKzSaveSubsystem::Deinitialize()
{
	IKzSaveParticipant::OnProfileChanged().Remove(ProfileChangedHandle);
	FWorldDelegates::OnWorldInitializedActors.Remove(ActorsInitializedHandle);
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	GetGameInstance()->OnLocalPlayerAddedEvent.Remove(LocalPlayerHandle);

	if (!PendingSaves.IsEmpty())
	{
		FinishThumbnail();
	}
	if (bProfileDirty)
	{
		WriteProfile();
	}
	FilePipe.WaitUntilEmpty();

	Super::Deinitialize();
}

void UKzSaveSubsystem::SaveGame(const FString& Slot, FText Label)
{
	StartSave(Slot, Label, false);
}

void UKzSaveSubsystem::Autosave(FText Label)
{
	StartSave(FString(), Label, true);
}

void UKzSaveSubsystem::LoadGame(const FString& Slot)
{
	StartLoad(Slot);
}

void UKzSaveSubsystem::StartSave(const FString& Slot, const FText& Label, bool bAutosave, FKzSaveDone OnDone)
{
	const UKzSaveSettings* Settings = UKzSaveSettings::Get();
	const double Now = FPlatformTime::Seconds();
	if (bAutosave && LastAutosaveTime >= 0.0 && Now - LastAutosaveTime < Settings->AutosaveMinInterval)
	{
		UE_LOG(LogKzSave, Log, TEXT("Autosave skipped: the last one was %.0f s ago."), Now - LastAutosaveTime);
		if (OnDone)
		{
			OnDone(false);
		}
		return;
	}

	const FString Target = bAutosave ? PickAutosaveSlot() : Slot;
	if (Target.IsEmpty())
	{
		UE_LOG(LogKzSave, Warning, TEXT("Save Game needs a slot."));
		if (OnDone)
		{
			OnDone(false);
		}
		return;
	}

	if (bAutosave)
	{
		LastAutosaveTime = Now;
	}

	++SavesInFlight;
	UE_LOG(LogKzSave, Log, TEXT("Saving %s (%s)."), *Target, *Label.ToString());
	OnSaveStarted.Broadcast(Target);

	Capture();

	FPendingSave& Save = PendingSaves.AddDefaulted_GetRef();
	Save.Slot = Target;
	Save.Label = Label;
	Save.bAutosave = bAutosave;
	Save.Map = Game->MapName;
	Save.PlayTime = Game->PlayTime;
	Save.Data = ToBytes(Game);
	Save.OnDone = MoveTemp(OnDone);

	LastSaved = Save.Data;
	CurrentSlot = Target;

	if (bThumbnailReady)
	{
		WritePending();
	}
	else
	{
		RequestThumbnail();
	}
}

void UKzSaveSubsystem::StartLoad(const FString& Slot, FKzSaveDone OnDone)
{
	ISaveGameSystem* System = GetSaveSystem();
	if (!System || Slot.IsEmpty())
	{
		UE_LOG(LogKzSave, Warning, TEXT("Load Game needs a slot."));
		if (OnDone)
		{
			OnDone(false);
		}
		return;
	}

	FilePipe.Launch(TEXT("KzSaveRead"), [System, File = GetFileName(Slot), Slot = FString(Slot), OnDone = MoveTemp(OnDone), WeakThis = TWeakObjectPtr<ThisClass>(this)]() mutable
	{
		TArray<uint8> Data;
		TArray<uint8> Backup;
		System->LoadGame(false, *File, 0, Data);
		System->LoadGame(false, *(File + BackupSuffix), 0, Backup);

		AsyncTask(ENamedThreads::GameThread, [WeakThis, Slot = MoveTemp(Slot), Data = MoveTemp(Data), Backup = MoveTemp(Backup), OnDone = MoveTemp(OnDone)]() mutable
		{
			UKzSaveSubsystem* This = WeakThis.Get();
			const bool bSuccess = This && This->FinishLoad(Slot, Data, Backup);
			if (OnDone)
			{
				OnDone(bSuccess);
			}
		});
	});
}

bool UKzSaveSubsystem::FinishLoad(const FString& Slot, TArray<uint8>& Data, TArray<uint8>& Backup)
{
	UKzSaveGame* Loaded = FromBytes<UKzSaveGame>(Data);
	if (!Loaded && !Backup.IsEmpty())
	{
		UE_LOG(LogKzSave, Warning, TEXT("%s is damaged or missing: loading its copy."), *Slot);
		Loaded = FromBytes<UKzSaveGame>(Backup);
		Data = MoveTemp(Backup);
	}

	const int32 MinVersion = UKzSaveSettings::Get()->MinCompatibleVersion;
	bool bSuccess = false;
	if (!Loaded)
	{
		UE_LOG(LogKzSave, Warning, TEXT("Couldn't load %s."), *Slot);
	}
	else if (Loaded->SaveVersion < MinVersion)
	{
		UE_LOG(LogKzSave, Warning, TEXT("%s is of Save Version %d, older than the Min Compatible Version %d."), *Slot, Loaded->SaveVersion, MinVersion);
	}
	else
	{
		UE_LOG(LogKzSave, Log, TEXT("Loaded %s."), *Slot);
		LastSaved = MoveTemp(Data);
		CurrentSlot = Slot;
		LastAutosaveTime = -1.0;
		StartGame(Loaded);
		bSuccess = true;
	}

	OnLoadFinished.Broadcast(Slot, bSuccess);
	return bSuccess;
}

void UKzSaveSubsystem::RevertToLastSave()
{
	UKzSaveGame* Saved = FromBytes<UKzSaveGame>(LastSaved);
	if (!Saved)
	{
		NewGame();
		return;
	}

	UE_LOG(LogKzSave, Log, TEXT("Back to the last save of %s."), CurrentSlot.IsEmpty() ? TEXT("this game") : *CurrentSlot);
	StartGame(Saved);
}

void UKzSaveSubsystem::NewGame()
{
	UE_LOG(LogKzSave, Log, TEXT("New game."));
	LastSaved.Reset();
	CurrentSlot.Reset();
	LastAutosaveTime = -1.0;

	UKzSaveGame* Fresh = NewObject<UKzSaveGame>(this);
	Fresh->SaveVersion = UKzSaveSettings::Get()->SaveVersion;
	StartGame(Fresh);
}

void UKzSaveSubsystem::StartGame(UKzSaveGame* NewGame)
{
	Game = NewGame;
	++Generation;
	PlayTimeBase = NewGame->PlayTime;
	PlayStart = FPlatformTime::Seconds();
	RestoreParticipants(EKzSaveScope::Game, *NewGame);
}

double UKzSaveSubsystem::GetPlayTime() const
{
	return PlayTimeBase + (FPlatformTime::Seconds() - PlayStart);
}

void UKzSaveSubsystem::GetParticipants(TArray<TPair<FName, UObject*>>& OutParticipants) const
{
	UGameInstance* GameInstance = GetGameInstance();
	if (GameInstance->Implements<UKzSaveParticipant>())
	{
		OutParticipants.Emplace(GameInstanceKey, GameInstance);
	}

	for (UGameInstanceSubsystem* Subsystem : GameInstance->GetSubsystemArrayCopy<UGameInstanceSubsystem>())
	{
		if (Subsystem->Implements<UKzSaveParticipant>())
		{
			OutParticipants.Emplace(Subsystem->GetClass()->GetFName(), Subsystem);
		}
	}

	for (const TPair<FName, TWeakObjectPtr<UObject>>& Pair : Registered)
	{
		if (UObject* Participant = Pair.Value.Get())
		{
			OutParticipants.Emplace(Pair.Key, Participant);
		}
	}
}

void UKzSaveSubsystem::Capture()
{
	TArray<TPair<FName, UObject*>> Participants;
	GetParticipants(Participants);
	for (const TPair<FName, UObject*>& Participant : Participants)
	{
		FKzSerializedData Data;
		if (IKzSaveParticipant::SaveObject(Participant.Value, EKzSaveScope::Game, Data))
		{
			Game->Participants.Add(Participant.Key, MoveTemp(Data));
		}
	}

	for (const TWeakObjectPtr<UKzSaveComponent>& Component : Components)
	{
		CaptureComponent(Component.Get());
	}

	Game->SaveVersion = UKzSaveSettings::Get()->SaveVersion;
	Game->PlayTime = GetPlayTime();
	Game->MapName = GetMapName(GetGameInstance()->GetWorld());
}

void UKzSaveSubsystem::RestoreParticipants(EKzSaveScope Scope, UKzSaveGame& From)
{
	TArray<TPair<FName, UObject*>> Participants;
	GetParticipants(Participants);
	for (const TPair<FName, UObject*>& Participant : Participants)
	{
		if (FKzSerializedData* Data = From.Participants.Find(Participant.Key))
		{
			IKzSaveParticipant::LoadObject(Participant.Value, Scope, *Data, From.SaveVersion);
		}
		else
		{
			IKzSaveParticipant::ResetObject(Participant.Value, Scope);
		}
	}
}

void UKzSaveSubsystem::RegisterSaveParticipant(UObject* Participant, FName Key)
{
	if (!Participant || Key.IsNone() || !Participant->Implements<UKzSaveParticipant>())
	{
		UE_LOG(LogKzSave, Warning, TEXT("Register Save Participant needs a Kz Save Participant and a key: %s, %s."), *GetNameSafe(Participant), *Key.ToString());
		return;
	}

	Registered.Add(Key, Participant);
	for (UKzSaveGame* From : { Game.Get(), Profile.Get() })
	{
		if (FKzSerializedData* Data = From->Participants.Find(Key))
		{
			IKzSaveParticipant::LoadObject(Participant, From == Game ? EKzSaveScope::Game : EKzSaveScope::Profile, *Data, From->SaveVersion);
		}
	}
}

void UKzSaveSubsystem::UnregisterSaveParticipant(UObject* Participant)
{
	for (auto It = Registered.CreateIterator(); It; ++It)
	{
		if (It.Value() == Participant)
		{
			FKzSerializedData Data;
			if (IKzSaveParticipant::SaveObject(Participant, EKzSaveScope::Game, Data))
			{
				Game->Participants.Add(It.Key(), MoveTemp(Data));
			}
			if (IKzSaveParticipant::SaveObject(Participant, EKzSaveScope::Profile, Data))
			{
				Profile->Participants.Add(It.Key(), MoveTemp(Data));
				HandleProfileChanged();
			}
			It.RemoveCurrent();
		}
	}
}

void UKzSaveSubsystem::ForgetSaveGroup(FGameplayTag Group)
{
	if (!Group.IsValid())
	{
		return;
	}

	int32 Forgotten = 0;
	for (auto It = Game->Actors.CreateIterator(); It; ++It)
	{
		if (It.Value().Group.MatchesTag(Group))
		{
			It.RemoveCurrent();
			++Forgotten;
		}
	}

	for (const TWeakObjectPtr<UKzSaveComponent>& Component : Components)
	{
		if (Component.IsValid() && Component->ResetGroup.MatchesTag(Group))
		{
			Component->bForgotten = true;
		}
	}

	UE_LOG(LogKzSave, Log, TEXT("Forgot %d saved actors of %s."), Forgotten, *Group.ToString());
}

FGuid UKzSaveSubsystem::MakeNamedID(const UKzSaveComponent& Component) const
{
	const FString Name = Component.SaveName.ToString();
	FGuid ID = FGuid::NewDeterministicGuid(Name);
	if (Component.GetOwner()->IsA<APawn>())
	{
		// Players of the same class share the name: each has its own state, in the order they come in
		const auto IsOfAnother = [&Component, &ID](const TWeakObjectPtr<UKzSaveComponent>& Each)
		{
			const APawn* Pawn = Each.IsValid() && Each.Get() != &Component && Each->SaveID == ID ? Cast<APawn>(Each->GetOwner()) : nullptr;
			return Pawn && Pawn->GetController();
		};
		for (int32 Number = 2; Components.ContainsByPredicate(IsOfAnother); ++Number)
		{
			ID = FGuid::NewDeterministicGuid(FString::Printf(TEXT("%s %d"), *Name, Number));
		}
	}
	return ID;
}

FGuid UKzSaveSubsystem::ResolveSaveID(const UKzSaveComponent& Component) const
{
	switch (Component.Identity)
	{
	case EKzSaveIdentity::Placed:
		UE_CLOG(!Component.IsPlaced(), LogKzSave, Warning, TEXT("%s isn't saved: its Identity is Placed, but it wasn't placed in a level. Use Named or Spawned."), *GetNameSafe(Component.GetOwner()));
		return Component.IsPlaced() ? Component.UniqueSaveID : FGuid();
	case EKzSaveIdentity::Named:
		return Component.SaveName.IsNone() ? FGuid() : MakeNamedID(Component);
	case EKzSaveIdentity::Spawned:
		if (Component.GetOwner() == RespawningActor)
		{
			return RespawningID;
		}
		// Its level hidden and shown again, it is the same one
		return Component.SaveID.IsValid() ? Component.SaveID : FGuid::NewGuid();
	}
	return FGuid();
}

bool UKzSaveSubsystem::RegisterComponent(UKzSaveComponent* Component)
{
	Components.RemoveAllSwap([](const TWeakObjectPtr<UKzSaveComponent>& Each) { return !Each.IsValid(); });
	Components.AddUnique(Component);
	Component->Generation = Generation;
	Component->bForgotten = false;
	if (Component->GetOwner() == RespawningActor)
	{
		// Placed, until it was taken from its place
		Component->Identity = EKzSaveIdentity::Spawned;
	}
	else if (Component->Identity == EKzSaveIdentity::Spawned && Component->IsPlaced())
	{
		// Known by its place until it leaves it, and wherever it was left
		Component->Identity = EKzSaveIdentity::Placed;
		Component->bSaveTransform = true;
	}
	Component->SaveID = ResolveSaveID(*Component);

	FKzActorSaveRecord* Record = Component->SaveID.IsValid() ? Game->Actors.Find(Component->SaveID) : nullptr;
	if (!Record)
	{
		return true;
	}
	if (Record->bDestroyed)
	{
		return false;
	}

	AActor* Owner = Component->GetOwner();
	if (SavesActor(*Component))
	{
		UKzSerializationLibrary::DeserializeObject(Owner, Record->ActorData, EKzSerializationMode::SaveGameProperties);
	}
	for (UActorComponent* Saved : GetSavedComponents(*Component))
	{
		if (FKzSerializedData* Data = Record->ComponentData.Find(Saved->GetName()))
		{
			UKzSerializationLibrary::DeserializeObject(Saved, *Data, EKzSerializationMode::SaveGameProperties);
		}
	}
	if (Record->bHasTransform && Component->Identity != EKzSaveIdentity::Spawned)
	{
		Owner->SetActorTransform(Record->Transform);
	}

	Component->bHasBeenRestored = true;
	return true;
}

void UKzSaveSubsystem::UnregisterComponent(UKzSaveComponent* Component, EEndPlayReason::Type Reason)
{
	Components.RemoveSwap(Component);
	if (!Component->SaveID.IsValid() || Component->Generation != Generation || Component->bForgotten)
	{
		return;
	}

	// Streamed out, or left for another map: the state it had goes with the game.
	if (Reason == EEndPlayReason::RemovedFromWorld || Reason == EEndPlayReason::LevelTransition)
	{
		CaptureComponent(Component, Reason == EEndPlayReason::RemovedFromWorld);
	}
	else if (Reason == EEndPlayReason::Destroyed)
	{
		if (Component->Identity == EKzSaveIdentity::Spawned)
		{
			Game->Actors.Remove(Component->SaveID);
		}
		else if (Component->bRememberDestroyed)
		{
			SetDestroyed(*Component);
		}
	}
}

void UKzSaveSubsystem::SetDestroyed(const UKzSaveComponent& Component)
{
	FKzActorSaveRecord& Record = Game->Actors.Add(Component.SaveID);
	Record.bDestroyed = true;
	Record.Group = Component.ResetGroup;
}

void UKzSaveSubsystem::HandleLeavingLevel(UKzSaveComponent& Component)
{
	if (Component.Identity != EKzSaveIdentity::Placed || !Component.SaveID.IsValid() || Component.Generation != Generation)
	{
		return;
	}

	if (!Component.bForgotten)
	{
		SetDestroyed(Component);
	}
	Component.Identity = EKzSaveIdentity::Spawned;
	Component.SaveID = FGuid::NewGuid();
}

void UKzSaveSubsystem::CaptureComponent(UKzSaveComponent* Component, bool bLevelGoing)
{
	if (!Component || !Component->SaveID.IsValid() || Component->Generation != Generation || Component->bForgotten)
	{
		return;
	}

	AActor* Owner = Component->GetOwner();
	const UKzItemComponent* Item = Owner->FindComponentByClass<UKzItemComponent>();
	const bool bSpawned = Component->Identity == EKzSaveIdentity::Spawned;

	// Loose, it would come back next to the one its holder brings: from its save, or made again with it. Its level going without
	// its holder, it stays there. A Named one is its holder's too, with its state.
	const bool bBrought = Item && Component->Identity != EKzSaveIdentity::Named && Algo::AnyOf(Item->GetHolders(), [Owner, bSpawned, bLevelGoing](const FKzItemHolder& Holder)
	{
		const AActor* Actor = Holder.GetActor();
		return Actor && (!bLevelGoing || Actor->GetLevel() == Owner->GetLevel()) && (IsSaved(Holder.Equipment) || (bSpawned && !Holder.PickedUpBy));
	});
	if (bBrought)
	{
		if (bSpawned)
		{
			Game->Actors.Remove(Component->SaveID);
		}
		else
		{
			SetDestroyed(*Component);
		}
		return;
	}
	Component->OnStateSaving.Broadcast();

	FKzActorSaveRecord Record;
	Record.Group = Component->ResetGroup;
	if (SavesActor(*Component))
	{
		Record.ActorData = UKzSerializationLibrary::SerializeObject(Owner, EKzSerializationMode::SaveGameProperties);
	}
	for (UActorComponent* Saved : GetSavedComponents(*Component))
	{
		Record.ComponentData.Add(Saved->GetName(), UKzSerializationLibrary::SerializeObject(Saved, EKzSerializationMode::SaveGameProperties));
	}

	if (Component->bSaveTransform || bSpawned)
	{
		Record.bHasTransform = true;
		Record.Transform = Owner->GetActorTransform();
	}
	if (bSpawned)
	{
		Record.SpawnClass = TSoftClassPtr<AActor>(Owner->GetClass());
		Record.Map = GetMapName(Owner->GetLevel()->IsPersistentLevel() ? UKzLevelSubsystem::GetLevelFor(*Owner) : Owner->GetLevel());
	}

	Game->Actors.Add(Component->SaveID, MoveTemp(Record));
}

void UKzSaveSubsystem::HandleActorsInitialized(const FActorsInitializedParams& Params)
{
	UWorld* World = Params.World;
	if (!World || !World->IsGameWorld() || World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	// Those of the streamed levels too: the ones shown before now waited for the world's actors
	SpawnSaved(*World->PersistentLevel);
	for (ULevel* Level : TArray<ULevel*>(World->GetLevels()))
	{
		if (Level && Level->bIsVisible)
		{
			HandleLevelAdded(Level, World);
		}
	}
}

void UKzSaveSubsystem::HandleLevelAdded(ULevel* Level, UWorld* World)
{
	// The cells of World Partition are of the world's map, whose actors came with it
	if (Level && World && World->IsGameWorld() && World->AreActorsInitialized() && World->GetGameInstance() == GetGameInstance() && GetMapName(Level) != GetMapName(World))
	{
		SpawnSaved(*Level);
	}
}

void UKzSaveSubsystem::SpawnSaved(ULevel& Level)
{
	UWorld* World = Level.OwningWorld;
	const FString Map = GetMapName(&Level);
	TArray<FGuid> ToSpawn;
	for (const TPair<FGuid, FKzActorSaveRecord>& Pair : Game->Actors)
	{
		const bool bThere = Components.ContainsByPredicate([&Pair](const TWeakObjectPtr<UKzSaveComponent>& Each) { return Each.IsValid() && Each->SaveID == Pair.Key; });
		if (!Pair.Value.SpawnClass.IsNull() && !Pair.Value.bDestroyed && Pair.Value.Map == Map && !bThere)
		{
			ToSpawn.Add(Pair.Key);
		}
	}

	for (const FGuid& ID : ToSpawn)
	{
		const FKzActorSaveRecord& Record = Game->Actors[ID];
		UClass* Class = Record.SpawnClass.LoadSynchronous();
		const FTransform Transform = Record.Transform;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.OverrideLevel = &Level;
		Params.bDeferConstruction = true;
		Params.TransformScaleMethod = ESpawnActorScaleMethod::OverrideRootScale;
		AActor* Actor = Class ? World->SpawnActor<AActor>(Class, Transform, Params) : nullptr;
		if (!Actor)
		{
			UE_LOG(LogKzSave, Warning, TEXT("Couldn't spawn %s again."), *Record.SpawnClass.ToString());
			Game->Actors.Remove(ID);
			continue;
		}

		RespawningActor = Actor;
		RespawningID = ID;
		Actor->FinishSpawning(Transform);
		RespawningActor = nullptr;
		RespawningID.Invalidate();
	}
}

void UKzSaveSubsystem::CaptureThumbnail()
{
	bThumbnailReady = false;
	RequestThumbnail();
}

void UKzSaveSubsystem::RequestThumbnail()
{
	if (bThumbnailRequested)
	{
		return;
	}

	Thumbnail.Reset();
	const UKzSaveSettings* Settings = UKzSaveSettings::Get();
	const FIntPoint Size = Settings->ThumbnailSize;
	if (!Settings->bCaptureThumbnail || Size.X <= 0 || Size.Y <= 0 || !GetGameInstance()->GetGameViewportClient())
	{
		FinishThumbnail();
		return;
	}

	// The JPG is made in the background, which only finds the module if it is already loaded.
	FModuleManager::Get().LoadModule(TEXT("ImageWrapper"));

	bThumbnailRequested = true;
	++ThumbnailRequestID;
	ViewportRenderedHandle = UGameViewportClient::OnViewportRendered().AddUObject(this, &ThisClass::HandleViewportRendered);
	ThumbnailTimeout = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		UE_LOG(LogKzSave, Log, TEXT("No thumbnail: it didn't come in time."));
		FinishThumbnail();
		return false;
	}), ThumbnailTimeoutSeconds);
}

void UKzSaveSubsystem::HandleViewportRendered(FViewport* Viewport)
{
	const UGameViewportClient* ViewportClient = GetGameInstance()->GetGameViewportClient();
	if (!ViewportClient || Viewport != ViewportClient->Viewport)
	{
		return;
	}

	UGameViewportClient::OnViewportRendered().Remove(ViewportRenderedHandle);
	ViewportRenderedHandle.Reset();

	const UKzSaveSettings* Settings = UKzSaveSettings::Get();
	TSharedRef<FKzThumbnailCapture, ESPMode::ThreadSafe> Capture = MakeShared<FKzThumbnailCapture, ESPMode::ThreadSafe>();
	Capture->Size = Settings->ThumbnailSize;
	Capture->Quality = Settings->ThumbnailQuality;
	ThumbnailCapture = Capture;

	// After the commands that drew the frame and before it is presented: without the UI, as a screenshot.
	ENQUEUE_RENDER_COMMAND(KzSaveThumbnail)([Viewport, SourceSize = Viewport->GetSizeXY(), Capture](FRHICommandListImmediate& RHICmdList)
	{
		FRHITexture* Source = Viewport->GetRenderTargetTexture();
		if (!Source || SourceSize.X <= 0 || SourceSize.Y <= 0)
		{
			return;
		}

		FRDGBuilder GraphBuilder(RHICmdList);
		FRDGTextureRef Input = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(Source, TEXT("KzSaveThumbnailSource")));
		Capture->Readback = MakeUnique<FRHIGPUTextureReadback>(TEXT("KzSaveThumbnail"));
		AddEnqueueCopyPass(GraphBuilder, Capture->Readback.Get(), AddThumbnailPasses(GraphBuilder, Input, SourceSize, Capture->Size));
		GraphBuilder.Execute();
	});

	ThumbnailPoll = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::PollThumbnail));
}

bool UKzSaveSubsystem::PollThumbnail(float DeltaTime)
{
	if (!ThumbnailCapture)
	{
		return false;
	}

	ENQUEUE_RENDER_COMMAND(KzSaveThumbnailRead)([Capture = ThumbnailCapture, RequestID = ThumbnailRequestID, WeakThis = TWeakObjectPtr<ThisClass>(this)](FRHICommandListImmediate&)
	{
		if (!Capture->Readback || !Capture->Readback->IsReady())
		{
			return;
		}

		const FIntPoint Size = Capture->Size;
		TArray<FColor> Pixels;
		int32 RowPitch = 0;
		if (const FColor* Data = static_cast<const FColor*>(Capture->Readback->Lock(RowPitch)))
		{
			Pixels.SetNumUninitialized(Size.X * Size.Y);
			for (int32 Y = 0; Y < Size.Y; ++Y)
			{
				FMemory::Memcpy(&Pixels[Y * Size.X], Data + Y * RowPitch, Size.X * sizeof(FColor));
			}
			Capture->Readback->Unlock();
		}
		Capture->Readback.Reset();

		UE::Tasks::Launch(TEXT("KzSaveThumbnail"), [Pixels = MoveTemp(Pixels), Size, Quality = Capture->Quality, RequestID, WeakThis]() mutable
		{
			TArray64<uint8> Jpg;
			if (!Pixels.IsEmpty())
			{
				FImageUtils::CompressImage(Jpg, TEXT("jpg"), FImageView(Pixels.GetData(), Size.X, Size.Y), Quality);
			}

			AsyncTask(ENamedThreads::GameThread, [Jpg = TArray<uint8>(Jpg.GetData(), static_cast<int32>(Jpg.Num())), RequestID, WeakThis]() mutable
			{
				if (UKzSaveSubsystem* This = WeakThis.Get())
				{
					This->HandleThumbnail(RequestID, MoveTemp(Jpg));
				}
			});
		});
	});
	return true;
}

void UKzSaveSubsystem::HandleThumbnail(uint32 RequestID, TArray<uint8>&& Jpg)
{
	if (bThumbnailRequested && RequestID == ThumbnailRequestID)
	{
		Thumbnail = MoveTemp(Jpg);
		FinishThumbnail();
	}
}

void UKzSaveSubsystem::FinishThumbnail()
{
	UGameViewportClient::OnViewportRendered().Remove(ViewportRenderedHandle);
	ViewportRenderedHandle.Reset();
	FTSTicker::GetCoreTicker().RemoveTicker(ThumbnailTimeout);
	FTSTicker::GetCoreTicker().RemoveTicker(ThumbnailPoll);
	ThumbnailCapture.Reset();
	bThumbnailRequested = false;
	bThumbnailReady = true;

	if (!PendingSaves.IsEmpty())
	{
		WritePending();
	}
}

UKzSaveHeader* UKzSaveSubsystem::MakeHeader(const FPendingSave& Save) const
{
	const UKzSaveSettings* Settings = UKzSaveSettings::Get();
	UClass* Class = Settings->HeaderClass.LoadSynchronous();

	UKzSaveHeader* Header = NewObject<UKzSaveHeader>(GetTransientPackage(), Class ? Class : UKzSaveHeader::StaticClass());
	Header->SlotName = Save.Slot;
	Header->MapName = Save.Map;
	Header->Label = Save.Label;
	Header->SaveTime = FDateTime::Now();
	Header->PlayTime = Save.PlayTime;
	Header->GameVersion = UKzAppLibrary::GetProjectVersion();
	Header->SaveVersion = Settings->SaveVersion;
	Header->bAutosave = Save.bAutosave;
	Header->Thumbnail = Thumbnail;
	Header->FillHeader(GetGameInstance());
	return Header;
}

void UKzSaveSubsystem::WritePending()
{
	TArray<FPendingSave> Saves = MoveTemp(PendingSaves);
	PendingSaves.Reset();

	for (FPendingSave& Save : Saves)
	{
		TArray<TPair<FString, TArray<uint8>>> Files;
		Files.Emplace(GetFileName(Save.Slot), MoveTemp(Save.Data));
		Files.Emplace(GetFileName(Save.Slot + HeaderSuffix), ToBytes(MakeHeader(Save)));

		WriteFiles(MoveTemp(Files), [WeakThis = TWeakObjectPtr<ThisClass>(this), Slot = Save.Slot, OnDone = MoveTemp(Save.OnDone)](bool bSuccess)
		{
			if (UKzSaveSubsystem* This = WeakThis.Get())
			{
				--This->SavesInFlight;
				UE_LOG(LogKzSave, Log, TEXT("%s %s."), bSuccess ? TEXT("Saved") : TEXT("Couldn't save"), *Slot);
				This->OnSaveFinished.Broadcast(Slot, bSuccess);
			}
			if (OnDone)
			{
				OnDone(bSuccess);
			}
		});
	}

	// The next save takes a thumbnail of its own.
	Thumbnail.Reset();
	bThumbnailReady = false;
}

void UKzSaveSubsystem::WriteFiles(TArray<TPair<FString, TArray<uint8>>>&& Files, TFunction<void(bool)>&& OnDone)
{
	ISaveGameSystem* System = GetSaveSystem();
	FilePipe.Launch(TEXT("KzSaveWrite"), [System, Files = MoveTemp(Files), OnDone = MoveTemp(OnDone)]() mutable
	{
		bool bSuccess = System != nullptr;
		for (const TPair<FString, TArray<uint8>>& File : Files)
		{
			TArray<uint8> Previous;
			if (bSuccess && System->LoadGame(false, *File.Key, 0, Previous))
			{
				System->SaveGame(false, *(File.Key + BackupSuffix), 0, Previous);
			}
			bSuccess = bSuccess && System->SaveGame(false, *File.Key, 0, File.Value);
		}

		AsyncTask(ENamedThreads::GameThread, [OnDone = MoveTemp(OnDone), bSuccess]()
		{
			OnDone(bSuccess);
		});
	});
}

FString UKzSaveSubsystem::GetUserFolder() const
{
	if (!UKzSaveSettings::Get()->bPerUserFolder)
	{
		return FString();
	}

	// The editor and builds without a platform have the null one, which is no player's.
	const ULocalPlayer* Player = GetGameInstance()->GetFirstGamePlayer();
	const FUniqueNetIdRepl Id = Player ? Player->GetPreferredUniqueNetId() : FUniqueNetIdRepl();
	return Id.IsValid() && Id.GetType() != FName(TEXT("NULL")) ? Id.ToString() : FString();
}

FString UKzSaveSubsystem::GetFileName(const FString& Slot) const
{
	const FString Folder = GetUserFolder();
	return Folder.IsEmpty() ? Slot : Folder / Slot;
}

FString UKzSaveSubsystem::GetFilePath(const FString& Slot) const
{
	return FPaths::ProjectSavedDir() / TEXT("SaveGames") / GetFileName(Slot) + TEXT(".sav");
}

FString UKzSaveSubsystem::PickAutosaveSlot() const
{
	const UKzSaveSettings* Settings = UKzSaveSettings::Get();
	FString Oldest;
	FDateTime OldestTime = FDateTime::MaxValue();
	for (int32 Index = 1; Index <= Settings->AutosaveCount; ++Index)
	{
		const FString Slot = FString::Printf(TEXT("%s%d"), *Settings->AutosaveSlot, Index);
		const FDateTime Time = IFileManager::Get().GetTimeStamp(*GetFilePath(Slot + HeaderSuffix));
		if (Time == FDateTime::MinValue())
		{
			return Slot;
		}
		if (Time < OldestTime)
		{
			OldestTime = Time;
			Oldest = Slot;
		}
	}
	return Oldest;
}

TArray<UKzSaveHeader*> UKzSaveSubsystem::GetSaveSlots()
{
	TArray<UKzSaveHeader*> Headers;
	ISaveGameSystem* System = GetSaveSystem();
	if (!System)
	{
		return Headers;
	}

	// Slots being written are listed as they will be.
	FilePipe.WaitUntilEmpty();

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *GetFilePath(FString(TEXT("*")) + HeaderSuffix), true, false);

	const int32 MinVersion = UKzSaveSettings::Get()->MinCompatibleVersion;
	for (const FString& File : Files)
	{
		const FString Slot = FPaths::GetBaseFilename(File).LeftChop(FCString::Strlen(HeaderSuffix));
		const FString HeaderFile = GetFileName(Slot + HeaderSuffix);

		TArray<uint8> Bytes;
		UKzSaveHeader* Header = System->LoadGame(false, *HeaderFile, 0, Bytes) ? FromBytes<UKzSaveHeader>(Bytes) : nullptr;
		if (!Header && System->LoadGame(false, *(HeaderFile + BackupSuffix), 0, Bytes))
		{
			Header = FromBytes<UKzSaveHeader>(Bytes);
		}
		if (Header)
		{
			Header->SlotName = Slot;
			Header->bIncompatible = Header->SaveVersion < MinVersion;
			Headers.Add(Header);
		}
	}

	Headers.Sort([](const UKzSaveHeader& A, const UKzSaveHeader& B) { return A.SaveTime > B.SaveTime; });
	return Headers;
}

bool UKzSaveSubsystem::DoesSlotExist(const FString& Slot) const
{
	ISaveGameSystem* System = GetSaveSystem();
	return System && !Slot.IsEmpty() && System->DoesSaveGameExist(*GetFileName(Slot), 0);
}

void UKzSaveSubsystem::DeleteSlot(const FString& Slot)
{
	ISaveGameSystem* System = GetSaveSystem();
	if (!System || Slot.IsEmpty())
	{
		return;
	}

	const FString File = GetFileName(Slot);
	FilePipe.Launch(TEXT("KzSaveDelete"), [System, File]()
	{
		for (const FString& Each : { File, File + BackupSuffix, File + HeaderSuffix, File + HeaderSuffix + BackupSuffix })
		{
			System->DeleteGame(false, *Each, 0);
		}
	});
	UE_LOG(LogKzSave, Log, TEXT("Deleted %s."), *Slot);
}

void UKzSaveSubsystem::SaveProfile()
{
	HandleProfileChanged();
}

void UKzSaveSubsystem::HandleLocalPlayerAdded(ULocalPlayer* Player)
{
	LoadProfile();
}

void UKzSaveSubsystem::LoadProfile()
{
	GetGameInstance()->OnLocalPlayerAddedEvent.Remove(LocalPlayerHandle);
	if (bProfileLoaded)
	{
		return;
	}
	bProfileLoaded = true;

	ISaveGameSystem* System = GetSaveSystem();
	const FString File = GetFileName(UKzSaveSettings::Get()->ProfileSlot);
	TArray<uint8> Bytes;
	UKzSaveGame* Loaded = System && System->LoadGame(false, *File, 0, Bytes) ? FromBytes<UKzSaveGame>(Bytes) : nullptr;
	if (!Loaded && System && System->LoadGame(false, *(File + BackupSuffix), 0, Bytes))
	{
		Loaded = FromBytes<UKzSaveGame>(Bytes);
	}

	if (Loaded)
	{
		Profile = Loaded;
	}
	UE_LOG(LogKzSave, Log, TEXT("%s"), Loaded ? *FString::Printf(TEXT("Profile loaded from %s."), *File) : TEXT("No profile yet."));
	RestoreParticipants(EKzSaveScope::Profile, *Profile);
}

void UKzSaveSubsystem::HandleProfileChanged()
{
	if (!bProfileLoaded || bProfileDirty)
	{
		return;
	}

	bProfileDirty = true;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		if (bProfileDirty)
		{
			WriteProfile();
		}
		return false;
	}));
}

void UKzSaveSubsystem::WriteProfile()
{
	bProfileDirty = false;

	TArray<TPair<FName, UObject*>> Participants;
	GetParticipants(Participants);
	for (const TPair<FName, UObject*>& Participant : Participants)
	{
		FKzSerializedData Data;
		if (IKzSaveParticipant::SaveObject(Participant.Value, EKzSaveScope::Profile, Data))
		{
			Profile->Participants.Add(Participant.Key, MoveTemp(Data));
		}
	}
	Profile->SaveVersion = UKzSaveSettings::Get()->SaveVersion;

	TArray<TPair<FString, TArray<uint8>>> Files;
	Files.Emplace(GetFileName(UKzSaveSettings::Get()->ProfileSlot), ToBytes(Profile));
	WriteFiles(MoveTemp(Files), [](bool bSuccess)
	{
		if (!bSuccess)
		{
			UE_LOG(LogKzSave, Warning, TEXT("Couldn't write the profile."));
		}
	});
}