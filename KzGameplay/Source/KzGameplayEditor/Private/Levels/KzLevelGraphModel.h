// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Levels/KzLevelEditor.h"
#include "UObject/WeakObjectPtr.h"

class UKzLevelGraph;
class UWorld;
struct FKzLevelConnection;
struct FKzLevelNode;

enum class EKzLevelItemType : uint8
{
	None,
	Level,
	Gate,
	Connection
};

/** Something of a Level Graph that can be selected. */
struct FKzLevelItem
{
	EKzLevelItemType Type = EKzLevelItemType::None;
	FGuid ID;

	bool IsValid() const { return Type != EKzLevelItemType::None; }
	bool operator==(const FKzLevelItem& Other) const { return Type == Other.Type && ID == Other.ID; }

	static FKzLevelItem Level(const FGuid& ID) { return { EKzLevelItemType::Level, ID }; }
	static FKzLevelItem Gate(const FGuid& ID) { return { EKzLevelItemType::Gate, ID }; }
	static FKzLevelItem Connection(const FGuid& ID) { return { EKzLevelItemType::Connection, ID }; }
};

/** Where a gate is in the world. */
struct FKzLevelGateSpot
{
	FGuid Level;
	FVector Location = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;

	/** Its actor says so. Without one it is a guess, on the side of its level that faces the level it leads to. */
	bool bPlaced = false;
};

/** A level as the editor sees it. */
struct FKzLevelSpot
{
	FBox Box = FBox(ForceInit);
	FKzLevelMapInfo Map;
};

/**
 * What every panel of a Level Graph's editor shares: the graph, where its levels and gates are in the world, the selection, the folders
 * hidden, and the edits, each one an undo step.
 */
class FKzLevelGraphModel : public TSharedFromThis<FKzLevelGraphModel>
{
public:
	explicit FKzLevelGraphModel(UKzLevelGraph* InGraph);

	UKzLevelGraph* GetGraph() const { return Graph.Get(); }

	/** The graph has changed. Structure when there are levels, gates or connections more or fewer, or other names. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnChanged, bool /*bStructure*/);
	FOnChanged OnChanged;
	FSimpleMulticastDelegate OnSelectionChanged;

	/** After an edit made outside, such as the details panel's or an undo. */
	void NotifyChanged(bool bStructure);

	/** Reads what the maps say again, and the places that depend on it. */
	void RefreshMaps();

	const FKzLevelSpot* FindLevelSpot(const FGuid& Level) const { return LevelSpots.Find(Level); }
	const FKzLevelGateSpot* FindGateSpot(const FGuid& Gate) const { return GateSpots.Find(Gate); }

	/** How far apart the two gates of a connection are. */
	double GetGap(const FKzLevelConnection& Connection) const;

	/** Gates this close count as meeting. */
	static constexpr double MeetDistance = 50.0;

	const TArray<FKzLevelItem>& GetSelection() const { return Selection; }

	/** The only item selected, or none. */
	FKzLevelItem GetSelected() const { return Selection.Num() == 1 ? Selection[0] : FKzLevelItem(); }
	bool IsSelected(const FKzLevelItem& Item) const { return Selection.Contains(Item); }
	void Select(const TArray<FKzLevelItem>& Items);
	void Select(const FKzLevelItem& Item) { Select(Item.IsValid() ? TArray<FKzLevelItem>{ Item } : TArray<FKzLevelItem>()); }
	void ToggleSelected(const FKzLevelItem& Item);

	/** Folders of the list hidden in the views, by their path. Not saved. */
	bool IsFolderHidden(const FString& Folder) const;
	void SetFolderHidden(const FString& Folder, bool bHidden);
	bool IsVisible(const FKzLevelNode& Level) const;

	/** One for everything filed under the same root. */
	FLinearColor GetColor(const FKzLevelNode& Level) const;

	/** "Level -> Level", or the names of the level or gate. */
	FText Describe(const FKzLevelItem& Item) const;

	/** The edits. Moving is part of the drag's own transaction; the rest open theirs. */
	FGuid AddLevel(const FVector& Position);
	FGuid AddGate(const FGuid& Level);
	void Connect(const FKzLevelItem& From, const FKzLevelItem& To);
	void AddWayBack(const FGuid& Connection);
	void BringGatesTogether(const FGuid& Connection);
	void MoveLevels(const TMap<FGuid, FVector>& Positions);
	void SetStartLevel(const FGuid& Level);
	void SetMap(const FGuid& Level, UWorld* Map);
	void DuplicateSelection();
	void DeleteSelection();

	/** How much the levels being moved have to move more for one of their seamless connections to meet; zero when none is within Range. */
	FVector FindSnap(const TMap<FGuid, FVector>& Positions, double Range) const;

private:
	FKzLevelNode* FindMutableLevel(const FGuid& ID) const;

	/** Item's own gate, or a new one in the level it is, named after the level it leads to. */
	FGuid GetOrAddGate(const FKzLevelItem& Item, const FKzLevelNode& Other);
	FGuid AddGateTo(FKzLevelNode& Level, const FString& Name);
	void SetExit(const FGuid& From, const FGuid& To);
	FString MakeUniqueLabel(const FString& Label) const;
	void UpdateSpots();
	void PlaceUnplacedGates();

	TWeakObjectPtr<UKzLevelGraph> Graph;
	TMap<FGuid, FKzLevelMapInfo> Maps;
	TMap<FGuid, FKzLevelSpot> LevelSpots;
	TMap<FGuid, FKzLevelGateSpot> GateSpots;
	TArray<FKzLevelItem> Selection;
	TSet<FString> HiddenFolders;

	/** The first part of every Label, in order: what gives each its color. */
	TArray<FString> Roots;
};