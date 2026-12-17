// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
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
};

/**
 * Runs Action for each actor its sensor senses, with the volume as Instigator and the actor as Target, and resets that run when the
 * actor leaves, so tasks with Revert On Reset undo what they did: a tag only while inside, a sequence that stops on leaving. The
 * sensor's filters pick who counts, such as only the player. It runs where the sensor scans: the server, or standalone.
 */
UCLASS(HideCategories = (Input, Physics, Collision, LOD, Cooking, Replication, HLOD, Rendering))
class KZGAMEPLAY_API AKzActionVolume : public AActor
{
	GENERATED_BODY()

public:
	AKzActionVolume();

	UPROPERTY(EditAnywhere, Category = "Action Volume")
	FScriptableAction Action;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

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

	UFUNCTION()
	void HandleEnter(const FKzOverlapResult& OverlapInfo);

	UFUNCTION()
	void HandleLeave(const FKzOverlapResult& OverlapInfo);
};