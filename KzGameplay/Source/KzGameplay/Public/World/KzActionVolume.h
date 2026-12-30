// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "GameFramework/Actor.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzActionVolume.generated.h"

class UBillboardComponent;
class UKzSensorComponent;
class UScriptableActionRunner;
struct FKzOverlapResult;

USTRUCT()
struct FKzActionVolumeOccupant
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AActor> Actor;

	/** Its own copy of the action. */
	UPROPERTY()
	TObjectPtr<UScriptableActionRunner> Run;

	/** Until the next run, with Repeat While Inside. */
	FTimerHandle RepeatTimer;
};

/**
 * Runs Action for each actor its sensor senses, with the volume as Instigator and the actor as Target, and resets that run when the
 * actor leaves, so tasks with Revert On Reset undo what they did: a tag only while inside, a sequence that stops on leaving. With
 * Repeat While Inside, it runs again and again until then. The sensor's filters pick who counts, such as only the player. It runs
 * where the sensor scans: the server, or standalone.
 */
UCLASS(HideCategories = (Input, Physics, Collision, LOD, Cooking, Replication, HLOD, Rendering))
class KZGAMEPLAY_API AKzActionVolume : public AActor
{
	GENERATED_BODY()

public:
	AKzActionVolume();

	UPROPERTY(EditAnywhere, Category = "Action Volume")
	FScriptableAction Action;

	/** Runs Action again each time it finishes, for as long as the actor stays inside. The run that finished is reset before the next one. */
	UPROPERTY(EditAnywhere, Category = "Action Volume")
	bool bRepeatWhileInside = false;

	/** Seconds from the end of a run to the next one. */
	UPROPERTY(EditAnywhere, Category = "Action Volume", meta = (EditCondition = "bRepeatWhileInside", EditConditionHides, ClampMin = "0", Units = "Seconds"))
	float RepeatDelay = 1.0f;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual bool IsLevelBoundsRelevant() const override { return false; }

protected:
	/** Its shape, and who counts. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UKzSensorComponent> SensorComponent;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent = nullptr;
#endif

private:
	UPROPERTY(Transient)
	TArray<FKzActionVolumeOccupant> Occupants;

	FKzActionVolumeOccupant* FindOccupant(const AActor* Actor);

	/** Runs Action for an actor inside, resetting its last run. */
	void StartRun(AActor* Actor);

	/** Runs Action again for an actor inside after Repeat Delay. */
	void Repeat(AActor* Actor);

	/** Stops and undoes the run of those no longer in Occupants, so that nothing repeats. */
	void StopRuns(TConstArrayView<FKzActionVolumeOccupant> Left);

	UFUNCTION()
	void HandleEnter(const FKzOverlapResult& OverlapInfo);

	UFUNCTION()
	void HandleLeave(const FKzOverlapResult& OverlapInfo);
};