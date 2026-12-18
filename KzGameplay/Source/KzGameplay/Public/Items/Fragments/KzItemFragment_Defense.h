// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Items/KzItemFragment.h"
#include "UObject/SoftObjectPtr.h"
#include "KzItemFragment_Defense.generated.h"

class UKzDefenseGraph;
class UPhysicalMaterial;

/**
 * An item its holder defends with, such as a shield: how it stops hits is its graph, which the project's defense graph asks at its Item Defense
 * node, or every hit asks without one. Put away, it defends nothing. While equipped it gives the graph's Equipped Tags, for the abilities that need
 * them.
 */
UCLASS(ClassGroup = "Weapons", DisplayName = "Defense")
class KZGAMEPLAY_API UKzItemFragment_Defense : public UKzItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	TSoftObjectPtr<UKzDefenseGraph> Graph;

	/** What a blow the item stops lands on, as its defense cue's surface: wood for a wooden shield. None sends the cue without one. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	TObjectPtr<UPhysicalMaterial> PhysicalMaterial;

	virtual void GetRequiredFragments(TArray<TSubclassOf<UKzItemFragment>>& OutRequired) const override;
	virtual void GetEquippedTags(FGameplayTagContainer& OutTags) const override;
	virtual void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths) const override;
};