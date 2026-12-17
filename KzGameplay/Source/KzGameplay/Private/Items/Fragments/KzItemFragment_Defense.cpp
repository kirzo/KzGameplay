// Copyright 2026 kirzo

#include "Items/Fragments/KzItemFragment_Defense.h"
#include "Combat/KzDefenseGraph.h"
#include "Items/Fragments/KzItemFragment_Equippable.h"

void UKzItemFragment_Defense::GetRequiredFragments(TArray<TSubclassOf<UKzItemFragment>>& OutRequired) const
{
	OutRequired.Add(UKzItemFragment_Equippable::StaticClass());
}

void UKzItemFragment_Defense::GetEquippedTags(FGameplayTagContainer& OutTags) const
{
	if (const UKzDefenseGraph* Defense = Graph.LoadSynchronous())
	{
		OutTags.AppendTags(Defense->EquippedTags);
	}
}

void UKzItemFragment_Defense::GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths) const
{
	if (!Graph.IsNull())
	{
		OutPaths.Add(Graph.ToSoftObjectPath());
	}
}