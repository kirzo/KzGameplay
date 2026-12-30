// Copyright 2026 kirzo

#include "Levels/KzLevelGraph.h"
#include "Levels/KzLevelSettings.h"

#include "Engine/World.h"

FText FKzLevelNode::GetPlaceName() const
{
	int32 Dot = INDEX_NONE;
	return !DisplayName.IsEmpty() ? DisplayName : FText::FromString(Label.FindLastChar(TEXT('.'), Dot) ? Label.RightChop(Dot + 1) : Label);
}

FString FKzLevelNode::GetFolder() const
{
	int32 Dot = INDEX_NONE;
	return Label.FindLastChar(TEXT('.'), Dot) ? Label.Left(Dot) : FString();
}

const UKzLevelGraph* UKzLevelGraph::Get()
{
	return UKzLevelSettings::Get()->Graph.LoadSynchronous();
}

const FKzLevelNode* UKzLevelGraph::FindLevel(const FGuid& ID) const
{
	return Levels.FindByPredicate([&ID](const FKzLevelNode& Level) { return Level.ID == ID; });
}

const FKzLevelNode* UKzLevelGraph::FindLevelByMap(const FString& PackageName) const
{
	return PackageName.IsEmpty() ? nullptr : Levels.FindByPredicate([&PackageName](const FKzLevelNode& Level) { return Level.Map.GetLongPackageName() == PackageName; });
}

const FKzLevelGateEntry* UKzLevelGraph::FindGate(const FGuid& ID) const
{
	const FKzLevelNode* Level = FindLevelOfGate(ID);
	return Level ? Level->Gates.FindByPredicate([&ID](const FKzLevelGateEntry& Gate) { return Gate.ID == ID; }) : nullptr;
}

const FKzLevelNode* UKzLevelGraph::FindLevelOfGate(const FGuid& GateID) const
{
	return Levels.FindByPredicate([&GateID](const FKzLevelNode& Level)
	{
		return Level.Gates.ContainsByPredicate([&GateID](const FKzLevelGateEntry& Gate) { return Gate.ID == GateID; });
	});
}

const FKzLevelConnection* UKzLevelGraph::FindConnection(const FGuid& ID) const
{
	return Connections.FindByPredicate([&ID](const FKzLevelConnection& Connection) { return Connection.ID == ID; });
}

const FKzLevelConnection* UKzLevelGraph::FindExit(const FGuid& GateID) const
{
	return Connections.FindByPredicate([&GateID](const FKzLevelConnection& Connection) { return Connection.From == GateID; });
}

const FKzLevelConnection* UKzLevelGraph::FindWayBack(const FKzLevelConnection& Connection) const
{
	return Connections.FindByPredicate([&Connection](const FKzLevelConnection& Other) { return Other.From == Connection.To && Other.To == Connection.From; });
}