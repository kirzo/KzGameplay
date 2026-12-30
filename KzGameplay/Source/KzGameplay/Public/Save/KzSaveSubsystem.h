// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "GameplayTagContainer.h"
#include "Save/KzSaveParticipant.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tasks/Pipe.h"
#include "KzSaveSubsystem.generated.h"

class AActor;
class FViewport;
class UKzSaveComponent;
class UKzSaveGame;
class UKzSaveHeader;
class ULevel;
class ULocalPlayer;
class UWorld;
struct FActorsInitializedParams;
struct FKzThumbnailCapture;

KZGAMEPLAY_API DECLARE_LOG_CATEGORY_EXTERN(LogKzSave, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKzSaveStartedSignature, const FString&, Slot);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FKzSaveFinishedSignature, const FString&, Slot, bool, bSuccess);

using FKzSaveDone = TFunction<void(bool bSuccess)>;

/**
 * Saving and loading games. The game being played lives in memory next to the last one saved or loaded, which Revert To Last Save
 * goes back to. A save captures the participants (the game instance, its subsystems that are Kz Save Participants and those
 * registered) and the actors with a Kz Save Component, and writes the slot and its header in the background, each with a .bak copy
 * of the one before. The profile slot holds what every game shares and is written by itself when it changes. The game starts new
 * with the profile loaded. LogKzSave tells what it does; kz.Save.List shows the slots.
 */
UCLASS()
class KZGAMEPLAY_API UKzSaveSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UKzSaveSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Saves the game being played in Slot, with Label as the header's place name, such as a checkpoint's. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void SaveGame(const FString& Slot, FText Label);

	/** Saves in the oldest autosave slot of Project Settings -> Kz Save, unless the last autosave was too recent. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void Autosave(FText Label);

	/** Reads Slot and makes it the game being played: the participants get its state now, and the actors as their levels load. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void LoadGame(const FString& Slot);

	/** Back to the last game saved or loaded, without reading the disk; a new game if there is none. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void RevertToLastSave();

	/** Resets everything of Game scope. The profile stays. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void NewGame();

	/** Takes the thumbnail of the next save now, such as before a fade that would leave it black. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void CaptureThumbnail();

	/** The header of every slot, newest first. Those of an older Save Version than the Min Compatible one are marked Incompatible. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	TArray<UKzSaveHeader*> GetSaveSlots();

	UFUNCTION(BlueprintPure, Category = "Save")
	bool DoesSlotExist(const FString& Slot) const;

	/** Deletes the slot, its header and their copies. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void DeleteSlot(const FString& Slot);

	/** The slot last saved or loaded; empty in a new game. */
	UFUNCTION(BlueprintPure, Category = "Save")
	FString GetCurrentSlot() const { return CurrentSlot; }

	UFUNCTION(BlueprintPure, Category = "Save")
	bool IsSaving() const { return SavesInFlight > 0; }

	/** Adds an object that isn't the game instance or one of its subsystems; Key must stay the same between sessions. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void RegisterSaveParticipant(UObject* Participant, FName Key);

	UFUNCTION(BlueprintCallable, Category = "Save")
	void UnregisterSaveParticipant(UObject* Participant);

	/** Forgets what was saved of the actors in Group, as if they had never been played with. Those in the world now aren't saved until the map reloads them. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void ForgetSaveGroup(FGameplayTag Group);

	/** Writes the profile soon: for Blueprint participants of Profile scope when they change. */
	UFUNCTION(BlueprintCallable, Category = "Save")
	void SaveProfile();

	UPROPERTY(BlueprintAssignable, Category = "Save")
	FKzSaveStartedSignature OnSaveStarted;

	UPROPERTY(BlueprintAssignable, Category = "Save")
	FKzSaveFinishedSignature OnSaveFinished;

	UPROPERTY(BlueprintAssignable, Category = "Save")
	FKzSaveFinishedSignature OnLoadFinished;

	/** Save Game and Load Game that tell when they are done. An autosave takes Slot empty. */
	void StartSave(const FString& Slot, const FText& Label, bool bAutosave, FKzSaveDone OnDone = nullptr);
	void StartLoad(const FString& Slot, FKzSaveDone OnDone = nullptr);

	const UKzSaveGame* GetGame() const { return Game; }
	const TArray<TWeakObjectPtr<UKzSaveComponent>>& GetComponents() const { return Components; }

	/** The participants, each with its key. */
	void GetParticipants(TArray<TPair<FName, UObject*>>& OutParticipants) const;

	/** A component begins: false when its actor was destroyed in this game and must go. */
	bool RegisterComponent(UKzSaveComponent* Component);
	void UnregisterComponent(UKzSaveComponent* Component, EEndPlayReason::Type Reason);
	void CaptureComponent(UKzSaveComponent* Component, bool bLevelGoing = false);

	/** Its actor is being taken to another level: one placed in the level it leaves is gone from it, and is saved from now on where it is. */
	void HandleLeavingLevel(UKzSaveComponent& Component);

	/** The id of the actor being spawned again with its state, which its Spawned component takes. */
	const AActor* GetRespawningActor() const { return RespawningActor; }
	const FGuid& GetRespawningID() const { return RespawningID; }

	/** The package name of World's map. */
	static FString GetMapName(const UWorld* World);

	/** The package name of the map of a level streamed in, or of its world's for the persistent one and the World Partition cells. */
	static FString GetMapName(const ULevel* Level);

private:
	/** The game being played. */
	UPROPERTY(Transient)
	TObjectPtr<UKzSaveGame> Game;

	UPROPERTY(Transient)
	TObjectPtr<UKzSaveGame> Profile;

	/** The last game saved or loaded, as written. */
	TArray<uint8> LastSaved;

	FString CurrentSlot;

	/** Raised by each load, revert and new game: components of before are stale and aren't saved. */
	int32 Generation = 0;

	TArray<TWeakObjectPtr<UKzSaveComponent>> Components;
	TMap<FName, TWeakObjectPtr<UObject>> Registered;

	double PlayTimeBase = 0.0;
	double PlayStart = 0.0;
	double LastAutosaveTime = -1.0;
	int32 SavesInFlight = 0;

	/** A save waiting for its thumbnail. */
	struct FPendingSave
	{
		FString Slot;
		FText Label;
		bool bAutosave = false;
		FString Map;
		double PlayTime = 0.0;
		TArray<uint8> Data;
		FKzSaveDone OnDone;
	};
	TArray<FPendingSave> PendingSaves;

	TArray<uint8> Thumbnail;
	bool bThumbnailReady = false;
	bool bThumbnailRequested = false;

	/** Raised by each thumbnail asked for, so one that comes back late is dropped. */
	uint32 ThumbnailRequestID = 0;

	TSharedPtr<FKzThumbnailCapture, ESPMode::ThreadSafe> ThumbnailCapture;
	FDelegateHandle ViewportRenderedHandle;
	FTSTicker::FDelegateHandle ThumbnailTimeout;
	FTSTicker::FDelegateHandle ThumbnailPoll;

	bool bProfileLoaded = false;
	bool bProfileDirty = false;
	FDelegateHandle ProfileChangedHandle;
	FDelegateHandle LocalPlayerHandle;
	FDelegateHandle ActorsInitializedHandle;
	FDelegateHandle LevelAddedHandle;

	const AActor* RespawningActor = nullptr;
	FGuid RespawningID;

	UE::Tasks::FPipe FilePipe{ TEXT("KzSave") };

	FString GetUserFolder() const;

	/** Slot's name for the save system, in the player's folder. */
	FString GetFileName(const FString& Slot) const;

	/** Where the save system writes Slot on disk. */
	FString GetFilePath(const FString& Slot) const;

	FString PickAutosaveSlot() const;
	FGuid ResolveSaveID(const UKzSaveComponent& Component) const;
	FGuid MakeNamedID(const UKzSaveComponent& Component) const;
	bool FinishLoad(const FString& Slot, TArray<uint8>& Data, TArray<uint8>& Backup);

	void Capture();
	void RestoreParticipants(EKzSaveScope Scope, UKzSaveGame& From);
	void StartGame(UKzSaveGame* NewGame);
	double GetPlayTime() const;

	UKzSaveHeader* MakeHeader(const FPendingSave& Save) const;
	void RequestThumbnail();

	/** Right after the game's viewport draws: the GPU shrinks the frame and copies it back, with nothing waiting for it. */
	void HandleViewportRendered(FViewport* Viewport);

	/** Each frame until the copy is back, then it becomes a JPG in the background. */
	bool PollThumbnail(float DeltaTime);

	void HandleThumbnail(uint32 RequestID, TArray<uint8>&& Jpg);
	void FinishThumbnail();
	void WritePending();

	/** Writes each file in the background after copying the one there to .bak; OnDone runs on the game thread. */
	void WriteFiles(TArray<TPair<FString, TArray<uint8>>>&& Files, TFunction<void(bool)>&& OnDone);

	void HandleLocalPlayerAdded(ULocalPlayer* Player);
	void LoadProfile();
	void HandleProfileChanged();
	void WriteProfile();

	void HandleActorsInitialized(const FActorsInitializedParams& Params);
	void HandleLevelAdded(ULevel* Level, UWorld* World);

	/** Spawns again, in Level, the Spawned actors saved in its map that aren't there. */
	void SpawnSaved(ULevel& Level);

	/** Remembers that Component's actor is gone. */
	void SetDestroyed(const UKzSaveComponent& Component);
};