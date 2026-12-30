// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

struct FKzLevelNode;

/** A Kz Level Gate placed in a map, in the map's own space. */
struct FKzPlacedLevelGate
{
	FVector Location = FVector::ZeroVector;

	/** Out of its level. */
	FVector Direction = FVector::ForwardVector;
};

/** What the editor knows of a level's map without loading it. */
struct FKzLevelMapInfo
{
	/** The map exists. */
	bool bExists = false;

	/** In the map's own space; not valid for an empty map or one that doesn't exist. */
	FBox Bounds = FBox(ForceInit);

	TMap<FGuid, FKzPlacedLevelGate> Gates;
};

/**
 * The editor side of the Level Graph outside its own editor: each map saves its gates in the asset registry, beside the bounds the engine
 * already saves, and the level editor's toolbar has a button that opens the game's graph, only in games that have one.
 */
namespace KzLevelEditor
{
	void Register();
	void Unregister();

	/** From the asset registry, with the gates of the map open as they are now, saved or not. */
	FKzLevelMapInfo FindMapInfo(const FKzLevelNode& Level);

	/** Opens the level's map, asking to save first, and selects the actor of GateID if it is valid and placed. */
	void OpenMap(const FKzLevelNode& Level, const FGuid& GateID = FGuid());

	/** Opens the game's Level Graph with the gate of GateID selected, if it has one. */
	void OpenGraph(const FGuid& GateID = FGuid());

	void Notify(const FText& Text);
}