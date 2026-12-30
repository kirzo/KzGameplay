// Copyright 2026 kirzo

#include "Levels/KzLevelGraphModel.h"
#include "Levels/KzLevelGraph.h"

#include "Engine/World.h"
#include "ScopedTransaction.h"

#define LOCTEXT_NAMESPACE "KzLevelGraphModel"

FKzLevelGraphModel::FKzLevelGraphModel(UKzLevelGraph* InGraph)
	: Graph(InGraph)
{
	RefreshMaps();
}

void FKzLevelGraphModel::NotifyChanged(bool bStructure)
{
	const UKzLevelGraph* Asset = Graph.Get();
	if (!Asset)
	{
		return;
	}

	const int32 Removed = Selection.RemoveAll([Asset](const FKzLevelItem& Item)
	{
		return (Item.Type == EKzLevelItemType::Level && !Asset->FindLevel(Item.ID))
			|| (Item.Type == EKzLevelItemType::Gate && !Asset->FindGate(Item.ID))
			|| (Item.Type == EKzLevelItemType::Connection && !Asset->FindConnection(Item.ID));
	});

	if (bStructure)
	{
		RefreshMaps();
	}
	else
	{
		UpdateSpots();
	}
	OnChanged.Broadcast(bStructure);
	if (Removed > 0)
	{
		OnSelectionChanged.Broadcast();
	}
}

void FKzLevelGraphModel::RefreshMaps()
{
	Maps.Reset();
	if (const UKzLevelGraph* Asset = Graph.Get())
	{
		for (const FKzLevelNode& Level : Asset->Levels)
		{
			Maps.Add(Level.ID, KzLevelEditor::FindMapInfo(Level));
		}
	}
	UpdateSpots();
}

void FKzLevelGraphModel::UpdateSpots()
{
	LevelSpots.Reset();
	GateSpots.Reset();
	Roots.Reset();
	const UKzLevelGraph* Asset = Graph.Get();
	if (!Asset)
	{
		return;
	}

	for (const FKzLevelNode& Level : Asset->Levels)
	{
		FString Root;
		if (Level.Label.Split(TEXT("."), &Root, nullptr))
		{
			Roots.AddUnique(Root);
		}

		FKzLevelSpot& Spot = LevelSpots.Add(Level.ID);
		if (const FKzLevelMapInfo* Map = Maps.Find(Level.ID))
		{
			Spot.Map = *Map;
		}

		if (Spot.Map.Bounds.IsValid)
		{
			// A floor on its own would be a sheet
			FBox Bounds = Spot.Map.Bounds;
			Bounds.Max.Z = FMath::Max(Bounds.Max.Z, Bounds.Min.Z + 100.0);
			Spot.Box = Bounds.ShiftBy(Level.Position);
		}
		else
		{
			const FVector Half = FVector::Max(Level.Size, FVector(100.0)) * 0.5;
			Spot.Box = FBox(Level.Position - FVector(Half.X, Half.Y, 0.0), Level.Position + FVector(Half.X, Half.Y, Half.Z * 2.0));
		}

		for (const FKzLevelGateEntry& Gate : Level.Gates)
		{
			FKzLevelGateSpot& GateSpot = GateSpots.Add(Gate.ID);
			GateSpot.Level = Level.ID;
			if (const FKzPlacedLevelGate* Placed = Spot.Map.Gates.Find(Gate.ID))
			{
				GateSpot.Location = Placed->Location + Level.Position;
				GateSpot.Direction = Placed->Direction;
				GateSpot.bPlaced = true;
			}
		}
	}
	Roots.Sort();
	PlaceUnplacedGates();
}

void FKzLevelGraphModel::PlaceUnplacedGates()
{
	const UKzLevelGraph* Asset = Graph.Get();
	for (const FKzLevelNode& Level : Asset->Levels)
	{
		const FBox& Box = LevelSpots.FindChecked(Level.ID).Box;
		const FVector Center = Box.GetCenter();
		const FVector Extent = FVector::Max(Box.GetExtent(), FVector(1.0));

		TMap<FIntVector, TArray<FGuid>> Sides;
		for (const FKzLevelGateEntry& Gate : Level.Gates)
		{
			if (GateSpots.FindChecked(Gate.ID).bPlaced)
			{
				continue;
			}

			const FKzLevelConnection* Link = Asset->Connections.FindByPredicate([&Gate](const FKzLevelConnection& Each) { return Each.From == Gate.ID || Each.To == Gate.ID; });
			const FKzLevelGateSpot* Other = Link ? GateSpots.Find(Link->From == Gate.ID ? Link->To : Link->From) : nullptr;
			const FKzLevelSpot* OtherLevel = Other ? LevelSpots.Find(Other->Level) : nullptr;

			// The side the gate it leads to is past, or towards the middle of its level when that one is a guess too.
			const FVector Target = OtherLevel ? (Other->bPlaced ? Other->Location : OtherLevel->Box.GetCenter()) : Center - FVector(Extent.X * 2.0, 0.0, 0.0);
			const FVector Toward = (Target - Center) / Extent;
			const FVector Size = Toward.GetAbs();
			FIntVector Side(0);
			const int32 Axis = Size.X >= Size.Y && Size.X >= Size.Z ? 0 : Size.Y >= Size.Z ? 1 : 2;
			Side[Axis] = Toward[Axis] >= 0.0 ? 1 : -1;
			Sides.FindOrAdd(Side).Add(Gate.ID);
		}

		for (const TPair<FIntVector, TArray<FGuid>>& Side : Sides)
		{
			// Side by side along it, on the ground of the walls, as the actors go
			const FVector Direction(Side.Key);
			const FVector Along = Side.Key.X != 0 ? FVector::YAxisVector : FVector::XAxisVector;
			for (int32 Index = 0; Index < Side.Value.Num(); ++Index)
			{
				const double Offset = (Index + 1.0) / (Side.Value.Num() + 1.0) * 2.0 - 1.0;
				FKzLevelGateSpot& Spot = GateSpots.FindChecked(Side.Value[Index]);
				Spot.Direction = Direction;
				Spot.Location = Center + Direction * Extent + Along * Extent * Offset;
				if (Side.Key.Z == 0)
				{
					Spot.Location.Z = Box.Min.Z;
				}
			}
		}
	}
}

double FKzLevelGraphModel::GetGap(const FKzLevelConnection& Connection) const
{
	const FKzLevelGateSpot* From = GateSpots.Find(Connection.From);
	const FKzLevelGateSpot* To = GateSpots.Find(Connection.To);
	return From && To ? FVector::Dist(From->Location, To->Location) : 0.0;
}

void FKzLevelGraphModel::Select(const TArray<FKzLevelItem>& Items)
{
	if (Selection != Items)
	{
		Selection = Items;
		OnSelectionChanged.Broadcast();
	}
}

void FKzLevelGraphModel::ToggleSelected(const FKzLevelItem& Item)
{
	TArray<FKzLevelItem> Items = Selection;
	if (Items.Remove(Item) == 0)
	{
		Items.Add(Item);
	}
	Select(Items);
}

bool FKzLevelGraphModel::IsFolderHidden(const FString& Folder) const
{
	for (FString Path = Folder; !Path.IsEmpty();)
	{
		if (HiddenFolders.Contains(Path))
		{
			return true;
		}
		int32 Dot = INDEX_NONE;
		Path = Path.FindLastChar(TEXT('.'), Dot) ? Path.Left(Dot) : FString();
	}
	return false;
}

void FKzLevelGraphModel::SetFolderHidden(const FString& Folder, bool bHidden)
{
	if (bHidden)
	{
		HiddenFolders.Add(Folder);
	}
	else
	{
		HiddenFolders.Remove(Folder);
	}
	OnChanged.Broadcast(false);
}

bool FKzLevelGraphModel::IsVisible(const FKzLevelNode& Level) const
{
	return HiddenFolders.IsEmpty() || !IsFolderHidden(Level.GetFolder());
}

FLinearColor FKzLevelGraphModel::GetColor(const FKzLevelNode& Level) const
{
	static const FLinearColor Colors[] = { FColor::FromHex(TEXT("#5F93C9")), FColor::FromHex(TEXT("#43A892")), FColor::FromHex(TEXT("#A07FD6")), FColor::FromHex(TEXT("#C98A5F")), FColor::FromHex(TEXT("#8FAF56")), FColor::FromHex(TEXT("#C76F9B")), FColor::FromHex(TEXT("#C4AC58")), FColor::FromHex(TEXT("#7C8CA0")) };
	FString Root;
	const int32 Index = Level.Label.Split(TEXT("."), &Root, nullptr) ? Roots.IndexOfByKey(Root) : INDEX_NONE;
	return Colors[FMath::Max(Index, 0) % UE_ARRAY_COUNT(Colors)];
}

FText FKzLevelGraphModel::Describe(const FKzLevelItem& Item) const
{
	const UKzLevelGraph* Asset = Graph.Get();
	if (Asset && Item.Type == EKzLevelItemType::Level)
	{
		const FKzLevelNode* Level = Asset->FindLevel(Item.ID);
		return Level ? Level->GetPlaceName() : FText::GetEmpty();
	}
	if (Asset && Item.Type == EKzLevelItemType::Gate)
	{
		const FKzLevelGateEntry* Gate = Asset->FindGate(Item.ID);
		return Gate ? FText::FromString(Gate->Name) : FText::GetEmpty();
	}
	if (const FKzLevelConnection* Connection = Asset && Item.Type == EKzLevelItemType::Connection ? Asset->FindConnection(Item.ID) : nullptr)
	{
		const FKzLevelNode* From = Asset->FindLevelOfGate(Connection->From);
		const FKzLevelNode* To = Asset->FindLevelOfGate(Connection->To);
		return FText::Format(LOCTEXT("Connection", "{0} \u2192 {1}"), From ? From->GetPlaceName() : FText::GetEmpty(), To ? To->GetPlaceName() : FText::GetEmpty());
	}
	return FText::GetEmpty();
}

FKzLevelNode* FKzLevelGraphModel::FindMutableLevel(const FGuid& ID) const
{
	return const_cast<FKzLevelNode*>(Graph->FindLevel(ID));
}

FString FKzLevelGraphModel::MakeUniqueLabel(const FString& Label) const
{
	FString Unique = Label;
	for (int32 Number = 2; Graph->Levels.ContainsByPredicate([&Unique](const FKzLevelNode& Level) { return Level.Label == Unique; }); ++Number)
	{
		Unique = FString::Printf(TEXT("%s%d"), *Label, Number);
	}
	return Unique;
}

FGuid FKzLevelGraphModel::AddLevel(const FVector& Position)
{
	const FScopedTransaction Transaction(LOCTEXT("AddLevel", "Add Level"));
	Graph->Modify();

	FKzLevelNode Level;
	Level.ID = FGuid::NewGuid();
	Level.Label = MakeUniqueLabel(TEXT("NewLevel"));
	Level.Position = Position;
	Graph->Levels.Add(Level);
	if (!Graph->StartLevel.IsValid())
	{
		Graph->StartLevel = Level.ID;
	}
	NotifyChanged(true);
	Select(FKzLevelItem::Level(Level.ID));
	return Level.ID;
}

FGuid FKzLevelGraphModel::AddGateTo(FKzLevelNode& Level, const FString& Name)
{
	FKzLevelGateEntry Gate;
	Gate.ID = FGuid::NewGuid();
	Gate.Name = Name;
	for (int32 Number = 2; Level.Gates.ContainsByPredicate([&Gate](const FKzLevelGateEntry& Each) { return Each.Name == Gate.Name; }); ++Number)
	{
		Gate.Name = FString::Printf(TEXT("%s %d"), *Name, Number);
	}
	Level.Gates.Add(Gate);
	return Gate.ID;
}

FGuid FKzLevelGraphModel::AddGate(const FGuid& Level)
{
	FKzLevelNode* Node = FindMutableLevel(Level);
	if (!Node)
	{
		return FGuid();
	}

	const FScopedTransaction Transaction(LOCTEXT("AddGate", "Add Gate"));
	Graph->Modify();
	const FGuid Gate = AddGateTo(*Node, TEXT("Gate"));
	NotifyChanged(true);
	Select(FKzLevelItem::Gate(Gate));
	return Gate;
}

FGuid FKzLevelGraphModel::GetOrAddGate(const FKzLevelItem& Item, const FKzLevelNode& Other)
{
	if (Item.Type == EKzLevelItemType::Gate)
	{
		return Item.ID;
	}
	FKzLevelNode* Level = FindMutableLevel(Item.ID);
	return Level ? AddGateTo(*Level, Other.GetPlaceName().ToString()) : FGuid();
}

void FKzLevelGraphModel::SetExit(const FGuid& From, const FGuid& To)
{
	if (FKzLevelConnection* Exit = const_cast<FKzLevelConnection*>(Graph->FindExit(From)))
	{
		Exit->To = To;
		return;
	}

	FKzLevelConnection Connection;
	Connection.ID = FGuid::NewGuid();
	Connection.From = From;
	Connection.To = To;
	Graph->Connections.Add(Connection);
}

void FKzLevelGraphModel::Connect(const FKzLevelItem& From, const FKzLevelItem& To)
{
	const FKzLevelNode* FromLevel = From.Type == EKzLevelItemType::Gate ? Graph->FindLevelOfGate(From.ID) : Graph->FindLevel(From.ID);
	const FKzLevelNode* ToLevel = To.Type == EKzLevelItemType::Gate ? Graph->FindLevelOfGate(To.ID) : Graph->FindLevel(To.ID);
	if (!FromLevel || !ToLevel || FromLevel == ToLevel)
	{
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("Connect", "Connect Levels"));
	Graph->Modify();
	const FGuid FromGate = GetOrAddGate(From, *ToLevel);
	const FGuid ToGate = GetOrAddGate(To, *FromLevel);
	SetExit(FromGate, ToGate);
	if (!Graph->FindExit(ToGate))
	{
		SetExit(ToGate, FromGate);
	}
	const FGuid Connection = Graph->FindExit(FromGate)->ID;
	NotifyChanged(true);
	Select(FKzLevelItem::Connection(Connection));
}

void FKzLevelGraphModel::AddWayBack(const FGuid& Connection)
{
	const FKzLevelConnection* Way = Graph->FindConnection(Connection);
	if (!Way || Graph->FindExit(Way->To))
	{
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("AddWayBack", "Add Way Back"));
	Graph->Modify();
	FKzLevelConnection Back;
	Back.ID = FGuid::NewGuid();
	Back.From = Way->To;
	Back.To = Way->From;
	Back.Transition = Way->Transition;
	Graph->Connections.Add(Back);
	NotifyChanged(true);
	Select(FKzLevelItem::Connection(Back.ID));
}

void FKzLevelGraphModel::BringGatesTogether(const FGuid& Connection)
{
	const FKzLevelConnection* Way = Graph->FindConnection(Connection);
	const FKzLevelGateSpot* From = Way ? FindGateSpot(Way->From) : nullptr;
	const FKzLevelGateSpot* To = Way ? FindGateSpot(Way->To) : nullptr;
	FKzLevelNode* Level = To ? FindMutableLevel(To->Level) : nullptr;
	if (!From || !Level)
	{
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("BringTogether", "Bring Gates Together"));
	Graph->Modify();
	Level->Position += From->Location - To->Location;
	NotifyChanged(false);
}

void FKzLevelGraphModel::MoveLevels(const TMap<FGuid, FVector>& Positions)
{
	Graph->Modify();
	for (const TPair<FGuid, FVector>& Position : Positions)
	{
		if (FKzLevelNode* Level = FindMutableLevel(Position.Key))
		{
			Level->Position = Position.Value;
		}
	}
	NotifyChanged(false);
}

FVector FKzLevelGraphModel::FindSnap(const TMap<FGuid, FVector>& Positions, double Range) const
{
	FVector Best = FVector::ZeroVector;
	double BestSize = Range;
	for (const FKzLevelConnection& Connection : Graph->Connections)
	{
		const FKzLevelGateSpot* From = FindGateSpot(Connection.From);
		const FKzLevelGateSpot* To = FindGateSpot(Connection.To);
		if (Connection.Transition != EKzLevelTransition::Seamless || !From || !To || Positions.Contains(From->Level) == Positions.Contains(To->Level))
		{
			continue;
		}

		const FKzLevelGateSpot* Mine = Positions.Contains(From->Level) ? From : To;
		const FKzLevelGateSpot* Other = Mine == From ? To : From;
		const FVector Move = Positions[Mine->Level] - Graph->FindLevel(Mine->Level)->Position;
		const FVector Missing = Other->Location - (Mine->Location + Move);
		if (Missing.Size() < BestSize)
		{
			BestSize = Missing.Size();
			Best = Missing;
		}
	}
	return Best;
}

void FKzLevelGraphModel::SetStartLevel(const FGuid& Level)
{
	const FScopedTransaction Transaction(LOCTEXT("SetStartLevel", "Set Start Level"));
	Graph->Modify();
	Graph->StartLevel = Level;
	NotifyChanged(false);
}

void FKzLevelGraphModel::SetMap(const FGuid& Level, UWorld* Map)
{
	const FScopedTransaction Transaction(LOCTEXT("SetMap", "Set Map"));
	Graph->Modify();
	if (FKzLevelNode* Node = FindMutableLevel(Level))
	{
		Node->Map = Map;
	}
	NotifyChanged(true);
}

void FKzLevelGraphModel::DuplicateSelection()
{
	TArray<FKzLevelNode> Copies;
	for (const FKzLevelItem& Item : Selection)
	{
		if (const FKzLevelNode* Level = Item.Type == EKzLevelItemType::Level ? Graph->FindLevel(Item.ID) : nullptr)
		{
			Copies.Add(*Level);
		}
	}
	if (Copies.IsEmpty())
	{
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("Duplicate", "Duplicate Levels"));
	Graph->Modify();
	TArray<FKzLevelItem> Added;
	for (FKzLevelNode& Copy : Copies)
	{
		// As big as it was, but its map belongs to the original.
		const FBox& Box = LevelSpots.FindChecked(Copy.ID).Box;
		Copy.ID = FGuid::NewGuid();
		Copy.Label = MakeUniqueLabel(Copy.Label);
		Copy.Position = FVector(Box.GetCenter().X, Box.GetCenter().Y + Box.GetSize().Y + 200.0, Box.Min.Z);
		Copy.Size = Box.GetSize();
		Copy.Map.Reset();
		for (FKzLevelGateEntry& Gate : Copy.Gates)
		{
			Gate.ID = FGuid::NewGuid();
		}
		Graph->Levels.Add(Copy);
		Added.Add(FKzLevelItem::Level(Copy.ID));
	}
	NotifyChanged(true);
	Select(Added);
}

void FKzLevelGraphModel::DeleteSelection()
{
	if (Selection.IsEmpty())
	{
		return;
	}

	const FScopedTransaction Transaction(LOCTEXT("Delete", "Delete"));
	Graph->Modify();

	TSet<FGuid> Gone;
	for (const FKzLevelItem& Item : Selection)
	{
		Gone.Add(Item.ID);
		if (const FKzLevelNode* Level = Item.Type == EKzLevelItemType::Level ? Graph->FindLevel(Item.ID) : nullptr)
		{
			for (const FKzLevelGateEntry& Gate : Level->Gates)
			{
				Gone.Add(Gate.ID);
			}
		}
	}

	Graph->Connections.RemoveAll([&Gone](const FKzLevelConnection& Each) { return Gone.Contains(Each.ID) || Gone.Contains(Each.From) || Gone.Contains(Each.To); });
	Graph->Levels.RemoveAll([&Gone](const FKzLevelNode& Each) { return Gone.Contains(Each.ID); });
	for (FKzLevelNode& Level : Graph->Levels)
	{
		Level.Gates.RemoveAll([&Gone](const FKzLevelGateEntry& Each) { return Gone.Contains(Each.ID); });
	}
	if (Gone.Contains(Graph->StartLevel))
	{
		Graph->StartLevel.Invalidate();
	}
	NotifyChanged(true);
}

#undef LOCTEXT_NAMESPACE