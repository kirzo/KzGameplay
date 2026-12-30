// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Save/KzSaveParticipant.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "KzCheckpointSubsystem.generated.h"

class AController;
class AKzCheckpoint;
class APawn;
class APlayerController;
class UPawnMovementComponent;
class UWorld;

KZGAMEPLAY_API DECLARE_LOG_CATEGORY_EXTERN(LogKzCheckpoint, Log, All);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FKzCheckpointRestartSignature);

/** The current checkpoint as saved: its transform too, to respawn there while it isn't loaded. */
USTRUCT()
struct FKzCheckpointSaveData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FGuid ID;

	/** As a package name. */
	UPROPERTY(SaveGame)
	FString Map;

	/** Its level in the Level Graph, for a game made of them. */
	UPROPERTY(SaveGame)
	FGuid Level;

	UPROPERTY(SaveGame)
	FTransform Transform;

	UPROPERTY(SaveGame)
	FText Label;
};

/**
 * The current checkpoint, and the one way back to it. Dying (Restart From Checkpoint), continuing from the menu (Continue Game) and
 * jumping to a checkpoint (Travel To Checkpoint) all fade out, get the game ready, open the checkpoint's map, with its level of the
 * Level Graph if the game has one, keep the players still until World Partition has loaded around the first, run the checkpoint's Respawn
 * Action for each and fade in the first one's camera. The game's GameMode places the players by calling Choose Player Start from its own.
 * kz.Checkpoint.List and kz.Checkpoint.Go jump between the loaded ones.
 */
UCLASS()
class KZGAMEPLAY_API UKzCheckpointSubsystem : public UGameInstanceSubsystem, public IKzSaveParticipant
{
	GENERATED_BODY()

public:
	static UKzCheckpointSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** For Choose Player Start, as Kz Game Mode Base calls it: the current checkpoint for the first player, and a point beside it for each of the others. A point where it is while it isn't loaded. Null with none in this map: the game mode then chooses as always. */
	UFUNCTION(BlueprintCallable, Category = "Checkpoint")
	AActor* ChoosePlayerStart(AController* Player);

	UFUNCTION(BlueprintCallable, Category = "Checkpoint")
	void SetCurrentCheckpoint(AKzCheckpoint* Checkpoint);

	/** The current checkpoint, while it is loaded. */
	UFUNCTION(BlueprintPure, Category = "Checkpoint")
	AKzCheckpoint* GetCurrentCheckpoint() const;

	UFUNCTION(BlueprintPure, Category = "Checkpoint")
	bool IsCurrentCheckpoint(const AKzCheckpoint* Checkpoint) const;

	const FKzCheckpointSaveData& GetCurrent() const { return Current; }

	/** The current checkpoint's level in the Level Graph, invalid without one or if it isn't in World's map. */
	FGuid GetCurrentLevel(const UWorld* World) const;

	/** After dying: back to the last save, at its checkpoint. */
	UFUNCTION(BlueprintCallable, Category = "Checkpoint")
	void RestartFromCheckpoint();

	/** From the menu: loads Slot and plays it from its checkpoint, or from its map without one. */
	UFUNCTION(BlueprintCallable, Category = "Checkpoint")
	void ContinueGame(const FString& Slot);

	/**
	 * Takes the player to Checkpoint, which becomes the current one, keeping the game. With New Game, a development jump: a new game with
	 * the Facts of its checkpoint and of every checkpoint before it in the Checkpoint Graph.
	 */
	UFUNCTION(BlueprintCallable, Category = "Checkpoint")
	void TravelToCheckpoint(AKzCheckpoint* Checkpoint, bool bNewGame = false);

	UFUNCTION(BlueprintPure, Category = "Checkpoint")
	bool IsRestarting() const { return Step != EStep::None; }

	UPROPERTY(BlueprintAssignable, Category = "Checkpoint")
	FKzCheckpointRestartSignature OnRestartStarted;

	/** The player is back in control. */
	UPROPERTY(BlueprintAssignable, Category = "Checkpoint")
	FKzCheckpointRestartSignature OnRestartFinished;

	/** The checkpoints loaded in World. */
	static TArray<AKzCheckpoint*> GetCheckpoints(const UWorld* World);

	virtual bool SaveState(EKzSaveScope Scope, FKzSerializedData& OutData) override;
	virtual void LoadState(EKzSaveScope Scope, FKzSerializedData& Data, int32 SaveVersion) override;
	virtual void ResetState(EKzSaveScope Scope) override;

private:
	enum class EStep : uint8
	{
		None,
		FadingOut,
		Preparing,
		Loading,
		Streaming
	};
	EStep Step = EStep::None;

	FKzCheckpointSaveData Current;

	TArray<TWeakObjectPtr<UPawnMovementComponent>> Frozen;
	FTSTicker::FDelegateHandle Ticker;
	FDelegateHandle PostLoadMapHandle;
	double StreamingStart = 0.0;

	static FKzCheckpointSaveData MakeData(const AKzCheckpoint& Checkpoint);

	/** The one way back: fades out, then Prepare gets the game ready and says whether it could; then the map opens. */
	void Restart(const FString& What, TFunction<void(TFunction<void(bool)>)>&& Prepare);
	void OpenMap();
	void HandlePostLoadMap(UWorld* World);
	bool TickStreaming(float DeltaTime);
	void Finish();

	/** The controllers of the players on this machine, the first one first. */
	TArray<APlayerController*> GetPlayers() const;
};