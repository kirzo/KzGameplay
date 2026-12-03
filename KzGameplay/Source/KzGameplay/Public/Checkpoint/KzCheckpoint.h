// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ScriptableConditions/ScriptableRequirement.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzCheckpoint.generated.h"

class APawn;
class UArrowComponent;
class UBillboardComponent;
class UCapsuleComponent;
class UKzFactPreset;
class UKzSaveComponent;
class UKzSensorComponent;
struct FKzOverlapResult;

/**
 * Where the player respawns: a character's capsule that settles on the ground as it is moved in the editor. It activates when the
 * player enters its sensor, tagged Sensor.Checkpoint, or with Activate: it becomes the current checkpoint, autosaves with its Label
 * and runs Activation Action. Restart From Checkpoint brings the player back here and runs Respawn Action, both with the player's
 * pawn as Player. It isn't a Player Start, so the GameMode doesn't pick it for a new game: its Choose Player Start asks the Kz
 * Checkpoint Subsystem.
 */
UCLASS(HideCategories = (Input, Physics, Collision, LOD, Cooking, Replication, HLOD, Rendering))
class KZGAMEPLAY_API AKzCheckpoint : public AActor
{
	GENERATED_BODY()

public:
	AKzCheckpoint();

	/** The place's name, such as "Old Bridge": the saves made here take it as their label. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	FText Label;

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

	/** Runs when the player respawns here: refill health, a get-up animation. */
	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	FScriptableAction RespawnAction;

	/** The story state of a development jump here: kz.Checkpoint.Go starts a new game with these facts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	TObjectPtr<UKzFactPreset> DevFacts;

	/** Moved in the editor, it settles on the ground under it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	bool bSnapToGround = true;

	/** Activates it, unless Activation Requirement isn't met or, with Once, it has activated before. */
	UFUNCTION(BlueprintCallable, Category = "Checkpoint")
	bool Activate();

	UFUNCTION(BlueprintPure, Category = "Checkpoint")
	bool HasActivated() const { return bActivated; }

	/** Stays the same between sessions. */
	FGuid GetCheckpointID() const;

	void RunRespawnAction(APawn* Player);

	/** Settles on the ground under it, if there is any within reach. */
	UFUNCTION(CallInEditor, Category = "Checkpoint")
	void SnapToGround();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

#if WITH_EDITOR
	virtual void PostEditMove(bool bFinished) override;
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

	bool TryActivate(APawn* Player);
	void Retry();
	void StopSensor();

	UFUNCTION()
	void HandleSensed(const FKzOverlapResult& OverlapInfo);
};