// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

/** Where a checkpoint is placed: its map, as a package name, and its actor. */
struct FKzCheckpointPlacement
{
	FString Map;
	FGuid Actor;
};

/**
 * The editor side of the Checkpoint Graph: its nodes' body, with their Facts and where they are placed; double click to open the map
 * and select the actor; and the level editor's toolbar button that opens the game's graph, with a menu to pick it.
 */
namespace KzCheckpointEditor
{
	void Register();
	void Unregister();

	/**
	 * Where each checkpoint is placed, by its node: from the asset registry, which knows the actors of maps saved with one file per
	 * actor without loading them, and from the map open, saved or not.
	 */
	TMap<FGuid, TArray<FKzCheckpointPlacement>> FindPlacements();

	/** Opens the game's Checkpoint Graph on the node of NodeID, if it has one; with no graph picked, says where to pick it. */
	void OpenGraph(const FGuid& NodeID);
}