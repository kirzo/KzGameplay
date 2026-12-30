// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Checkpoint/KzCheckpointGraph.h"
#include "GameFramework/Actor.h"
#include "ScriptableConditions/ScriptableRequirement.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzCheckpoint.generated.h"

class APawn;
class UArrowComponent;
class UBillboardComponent;
class UCapsuleComponent;
class UKzSaveComponent;
class UKzSensorComponent;
class UScriptableActionRunner;
struct FKzOverlapResult;

/**
 * Where the players respawn: a character's capsule that settles on the ground as it is moved in the editor. It is one checkpoint of
 * the game's Checkpoint Graph, which has its name, order and Facts; the actor has what needs the level. It activates when a player
 * enters its sensor, tagged Sensor.Checkpoint, or with Activate: it raises the Facts of its checkpoint, becomes the current one,
 * autosaves with its name and runs Activation Action. Restart From Checkpoint brings the players back here, side by side, and runs
 * Respawn Action for each, both with the player's pawn as Player. It isn't a Player Start, so the GameMode doesn't pick it for a new
 * game: its Choose Player Start asks the Kz Checkpoint Subsystem.
 */
UCLASS(HideCategories = (Input, Physics, Collision, LOD, Cooking, Replication, HLOD, Rendering))
class KZGAMEPLAY_API AKzCheckpoint : public AActor
{
	GENERATED_BODY()

public:
	AKzCheckpoint();

	/** Which checkpoint of the Checkpoint Graph of Project Settings -> Kz Checkpoints it is. One actor each. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	FKzCheckpointNodeRef Checkpoint;

	/** When it can activate, such as with no encounter going on. While it isn't met, the player inside activates it as soon as it is. */
	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	FScriptableRequirement ActivationRequirement;

	/** Activates when the player enters its sensor. Without it, only Activate does. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	bool bActivateOnSensor = true;

	/** Only the first time, also after loading. Without it, it activates each time the player enters. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	bool bOnce = true;

	/** Autosaves when it activates. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	bool bSave = true;

	/** Runs when it activates, after the autosave starts: effects. */
	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	FScriptableAction ActivationAction;

	/** Runs for each player that respawns here: refill health, a get-up animation. */
	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	FScriptableAction RespawnAction;

	/** Moved in the editor, it settles on the ground under it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	bool bSnapToGround = true;

	/** Activates it for Player, or for the first one with a pawn, unless Activation Requirement isn't met or, with Once, it has activated before. */
	UFUNCTION(BlueprintCallable, Category = "Checkpoint")
	bool Activate(APawn* Player = nullptr);

	UFUNCTION(BlueprintPure, Category = "Checkpoint")
	bool HasActivated() const { return bActivated; }

	/** Its node in the Checkpoint Graph, which saves keep. */
	FGuid GetCheckpointID() const { return Checkpoint.ID; }

	/** Its node, null without one or when the graph doesn't have it. */
	const FKzCheckpointNode* GetNode() const;

	/** The name the saves made here take. */
	UFUNCTION(BlueprintPure, Category = "Checkpoint")
	FText GetPlaceName() const;

	/** Its node's Label, or its own name without one: for logs and console commands. */
	FString Describe() const;

	/** Where the Slot-th player respawns: the first at the checkpoint and the others beside it, Join Distance apart. */
	FTransform GetPlayerSpot(int32 Slot) const;

	void RunRespawnAction(APawn* Player);

	/** Settles on the ground under it, if there is any within reach. */
	UFUNCTION(CallInEditor, Category = "Checkpoint")
	void SnapToGround();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITOR
	virtual void PostEditMove(bool bFinished) override;

	/** Its checkpoint, its map and its actor id, which the Checkpoint Graph's editor finds it by without loading the map. */
	virtual void GetAssetRegistryTags(FAssetRegistryTagsContext Context) const override;

	/** Map Check: without a checkpoint, with one the graph doesn't have, or with the same one as another actor. */
	virtual void CheckForErrors() override;

	static const FName CheckpointTag;
	static const FName MapTag;
	static const FName ActorTag;
#endif

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UCapsuleComponent> CapsuleComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UKzSensorComponent> SensorComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UKzSaveComponent> SaveComponent;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UArrowComponent> ArrowComponent;

	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent;
#endif

private:
	UPROPERTY(SaveGame)
	bool bActivated = false;

	FTimerHandle RetryTimer;

	/** Respawn Action, running for each player. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UScriptableActionRunner>> RespawnActions;

	bool TryActivate(APawn* Player);
	void Retry();
	void StopSensor();

	UFUNCTION()
	void HandleSensed(const FKzOverlapResult& OverlapInfo);
};