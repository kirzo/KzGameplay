// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KzEncounter.generated.h"

class UBillboardComponent;
class UKzEncounterComponent;
class UKzSaveComponent;
class UKzSensorComponent;
class UKzSplineAreaComponent;

/**
 * A fight placed in the level, such as an arena: its spawn points, waves and limits are set on its Encounter Component.
 * Its sensor is the one Start On Sensor waits for, and its spline the one of Use Combat Area: each only shows with its option.
 */
UCLASS(Blueprintable, HideCategories = (Input, Collision, Physics, LOD, Cooking, Replication, HLOD))
class KZAI_API AKzEncounter : public AActor
{
	GENERATED_BODY()

public:
	AKzEncounter();

	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<UKzEncounterComponent> EncounterComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<UKzSensorComponent> SensorComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<UKzSplineAreaComponent> CombatAreaComponent;

	/** Keeps whether it ended in the saved game. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Encounter")
	TObjectPtr<UKzSaveComponent> SaveComponent;

#if WITH_EDITORONLY_DATA
private:
	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent = nullptr;
#endif
};