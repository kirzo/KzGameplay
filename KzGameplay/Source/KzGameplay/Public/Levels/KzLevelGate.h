// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Levels/KzLevelGraph.h"
#include "KzLevelGate.generated.h"

class UArrowComponent;
class UBillboardComponent;

/**
 * A gate of the game's Level Graph, placed in the map of its level: where the characters leave it and where they arrive. A door between
 * two levels is two of them, one in each map, at the same place of the world and each with its arrow pointing out of its level.
 */
UCLASS(HideCategories = (Input, Physics, Collision, LOD, Cooking, Replication, HLOD, Rendering))
class KZGAMEPLAY_API AKzLevelGate : public AActor
{
	GENERATED_BODY()

public:
	AKzLevelGate();

	/** Which gate of its level it is. One actor each. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gate")
	FKzLevelGateRef Gate;

	FGuid GetGateID() const { return Gate.ID; }

#if WITH_EDITOR
	/** Map Check: without a gate, with one that isn't of this map's level, or with the same one as another actor. */
	virtual void CheckForErrors() override;
#endif

protected:
#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UArrowComponent> ArrowComponent;

	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent;
#endif
};