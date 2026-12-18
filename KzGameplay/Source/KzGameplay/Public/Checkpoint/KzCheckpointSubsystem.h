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

	UPROPERTY(SaveGame)
	FTransform Transform;

	UPROPERTY(SaveGame)
	FText Label;
};

/**
 * The current checkpoint, and the one way back to it. Dying (Restart From Checkpoint), continuing from the menu (Continue Game) and
 * jumping to a checkpoint (Travel To Checkpoint) all fade out, get the game ready, open the checkpoint's map, keep the player still
 * until World Partition has loaded around it, run the checkpoint's Respawn Action and fade in. The game's GameMode places the player
 * by calling Choose Player Start from its own. kz.Checkpoint.List and kz.Checkpoint.Go jump between the loaded ones.
 */
UCLASS()
class KZGAMEPLAY_API UKzCheckpointSubsystem : public UGameInstanceSubsystem, public IKzSaveParticipant
{
	GENERATED_BODY()

public:
	static UKzCheckpointSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** For Choose Player Start, as Kz Game Mode Base calls it: the current checkpoint, or a point where it is while it isn't loaded. Null with none in this map: the game mode then chooses as always. */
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

	TWeakObjectPtr<AActor> TempStart;
	TWeakObjectPtr<UPawnMovementComponent> FrozenMovement;
	FTSTicker::FDelegateHandle Ticker;
	FDelegateHandle PostLoadMapHandle;
	double StreamingStart = 0.0;

	static FKzCheckpointSaveData MakeData(const AKzCheckpoint& Checkpoint);

	/** The one way back: fades out, then Prepare gets the game ready and says whether it could; then the map opens. */
	void Restart(const FString& What, TFunction<void(TFunction<void(bool)>)>&& Prepare);
	void OpenMap();
	void HandlePostLoadMap(UWorld* World);
	bool TickStreaming(float DeltaTime);
	void Finish(APlayerController* Player, APawn* Pawn);
};