// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/Object.h"
#include "UObject/SoftObjectPtr.h"
#include "KzLevelGraph.generated.h"

class UWorld;

/** How the characters get from one level to another. */
UENUM(BlueprintType)
enum class EKzLevelTransition : uint8
{
	/** They walk across, with both levels loaded: the two gates have to meet. */
	Seamless,

	/** The screen fades and they appear at the gate they arrive at: for levels that don't touch. */
	Fade
};

/** A way in and out of a level. Its Kz Level Gate, placed in the level's map, says where it is. */
USTRUCT()
struct KZGAMEPLAY_API FKzLevelGateEntry
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid ID;

	/** What the Kz Level Gate placed in the map picks it by. */
	UPROPERTY(EditAnywhere, Category = "Gate")
	FString Name;
};

/** A level of the game: its map and where it goes in the world. */
USTRUCT()
struct KZGAMEPLAY_API FKzLevelNode
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid ID;

	/** Where it is filed, by parts with dots, such as Depths.Crypt: only to find it, so renaming it breaks nothing. Unique. */
	UPROPERTY(EditAnywhere, Category = "Level")
	FString Label;

	/** The place's name, such as "Old Crypt". Empty takes the last part of the Label. */
	UPROPERTY(EditAnywhere, Category = "Level")
	FText DisplayName;

	/** One map goes in one level only. */
	UPROPERTY(EditAnywhere, Category = "Level")
	TSoftObjectPtr<UWorld> Map;

	/** Where the map's origin goes in the world. */
	UPROPERTY(EditAnywhere, Category = "Transform", meta = (ShowUnits, Units = "cm"))
	FVector Position = FVector::ZeroVector;

	/** How big it is meant to be, until it has a map that says it. */
	UPROPERTY(EditAnywhere, Category = "Transform", meta = (ShowUnits, Units = "cm"))
	FVector Size = FVector(2000.0, 2000.0, 800.0);

	UPROPERTY(EditAnywhere, Category = "Level")
	TArray<FKzLevelGateEntry> Gates;

	/** Its Display Name, or the last part of its Label without one. */
	FText GetPlaceName() const;

	/** What its Label is filed under, empty at the root. */
	FString GetFolder() const;
};

/** One direction of a passage between two gates. The way back is another connection, with its own Facts and transition. */
USTRUCT()
struct KZGAMEPLAY_API FKzLevelConnection
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid ID;

	/** The gate it leaves by. A gate has one way out at most, and any number of ways in. */
	UPROPERTY()
	FGuid From;

	/** The gate it arrives at. */
	UPROPERTY()
	FGuid To;

	/** What has to have happened to cross it: each fact with at least its count. */
	UPROPERTY(EditAnywhere, Category = "Facts", meta = (ForceInlineRow))
	TMap<FGameplayTag, int32> RequiredFacts;

	/** What has happened by crossing it: each fact is raised to its count. */
	UPROPERTY(EditAnywhere, Category = "Facts", meta = (ForceInlineRow))
	TMap<FGameplayTag, int32> Facts;

	UPROPERTY(EditAnywhere, Category = "Transition")
	EKzLevelTransition Transition = EKzLevelTransition::Seamless;
};

/** Which gate of the game's Level Graph something is. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzLevelGateRef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gate")
	FGuid ID;
};

/**
 * Every level of a game made of separate rooms, where they are in the world and how to get from one to another. It is optional: the one
 * picked in Project Settings -> Kz Levels is the game's, and a game without one, such as an open world, has nothing of this.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Level Graph"))
class KZGAMEPLAY_API UKzLevelGraph : public UObject
{
	GENERATED_BODY()

public:
	/** The game's, from Project Settings -> Kz Levels. Null when the game doesn't use one. */
	static const UKzLevelGraph* Get();

	UPROPERTY(EditAnywhere, Category = "Levels")
	TArray<FKzLevelNode> Levels;

	UPROPERTY(EditAnywhere, Category = "Levels")
	TArray<FKzLevelConnection> Connections;

	/** Where a new game starts. */
	UPROPERTY()
	FGuid StartLevel;

	const FKzLevelNode* FindLevel(const FGuid& ID) const;

	/** The level whose map is this package, such as /Game/Maps/L_Crypt. */
	const FKzLevelNode* FindLevelByMap(const FString& PackageName) const;

	const FKzLevelGateEntry* FindGate(const FGuid& ID) const;
	const FKzLevelNode* FindLevelOfGate(const FGuid& GateID) const;

	const FKzLevelConnection* FindConnection(const FGuid& ID) const;

	/** The connection that leaves by the gate. */
	const FKzLevelConnection* FindExit(const FGuid& GateID) const;

	/** The connection between the same two gates the other way round. */
	const FKzLevelConnection* FindWayBack(const FKzLevelConnection& Connection) const;
};