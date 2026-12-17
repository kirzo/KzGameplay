// Copyright 2026 kirzo

#include "Combat/KzDefenseGraph.h"
#include "Combat/KzCombatSettings.h"
#include "Combat/KzCombatTypes.h"
#include "Combat/KzDefenseNodes.h"
#include "Equipment/KzEquipmentComponent.h"
#include "GameFramework/Actor.h"
#include "Items/Fragments/KzItemFragment_Defense.h"
#include "Items/Fragments/KzItemFragment_Equippable.h"
#include "Items/KzItemDefinition.h"

const FName UKzDefenseGraph::EntryName(TEXT("Hit"));

namespace
{
	/** How far a walk goes, against links that loop. */
	constexpr int32 MaxSteps = 64;

	/** The graph of each item Holder has equipped and not put away, in slot order, until Visit returns true. */
	bool ForEachItemGraph(const AActor& Holder, TFunctionRef<bool(const UKzDefenseGraph&, const FEquippedSlot&)> Visit)
	{
		const UKzEquipmentComponent* Equipment = Holder.FindComponentByClass<UKzEquipmentComponent>();
		if (!Equipment)
		{
			return false;
		}

		for (const FEquippedSlot& Slot : Equipment->GetSlots())
		{
			const UKzItemDefinition* Item = Slot.Instance.IsValid() ? Slot.Instance.ItemDef.Get() : nullptr;
			const UKzItemFragment_Defense* Defense = Item ? Item->FindFragmentByClass<UKzItemFragment_Defense>() : nullptr;
			const UKzItemFragment_Equippable* Equippable = Item ? Item->FindFragmentByClass<UKzItemFragment_Equippable>() : nullptr;
			const UKzDefenseGraph* Graph = Defense && !(Equippable && Equipment->IsStowed(Slot, *Equippable)) ? Defense->Graph.LoadSynchronous() : nullptr;
			if (Graph && Visit(*Graph, Slot))
			{
				return true;
			}
		}
		return false;
	}

	/** Where an output leads, or INDEX_NONE. */
	int32 Follow(const FKzGraphData& Data, int32 Node, FName Output)
	{
		const int32 Index = Output.IsNone() ? INDEX_NONE : Data.FindOutput(Node, Output);
		const TConstArrayView<FKzGraphLink> Links = Index != INDEX_NONE ? Data.GetLinks(Node, Index) : TConstArrayView<FKzGraphLink>();
		return Links.IsEmpty() ? INDEX_NONE : Links[0].Node;
	}
}

const FKzDefenseNode_Defend* FKzHitDefense::GetDefend() const
{
	const FKzGraphData* Data = Graph ? &Graph->GetData() : nullptr;
	return Data && Node >= 0 && Node < Data->NumNodes() ? Data->GetNode<FKzDefenseNode_Defend>(Node) : nullptr;
}

bool UKzDefenseGraph::ResolveHit(const FKzDefenseContext& Context, FKzHitDefense& OutDefense)
{
	const UKzDefenseGraph* Project = UKzCombatSettings::Get()->DefenseGraph.LoadSynchronous();
	return Project ? Project->Walk(Context, OutDefense, true) : ResolveItems(Context, OutDefense);
}

void UKzDefenseGraph::GetDefenderGraphs(const AActor& Defender, TArray<const UKzDefenseGraph*>& OutGraphs)
{
	if (const UKzDefenseGraph* Project = UKzCombatSettings::Get()->DefenseGraph.LoadSynchronous())
	{
		OutGraphs.Add(Project);
	}
	ForEachItemGraph(Defender, [&OutGraphs](const UKzDefenseGraph& Graph, const FEquippedSlot&)
	{
		OutGraphs.AddUnique(&Graph);
		return false;
	});
}

bool UKzDefenseGraph::Walk(const FKzDefenseContext& Context, FKzHitDefense& OutDefense, bool bItems) const
{
	const FKzGraphData& Graph = GetData();
	int32 Node = Graph.FindEntry(EntryName);
	for (int32 Step = 0; Node != INDEX_NONE && Step < MaxSteps; ++Step)
	{
		if (const FKzDefenseNode_Defend* Defend = Graph.GetNode<FKzDefenseNode_Defend>(Node))
		{
			OutDefense.Graph = this;
			OutDefense.Node = Node;
			OutDefense.Tag = Defend->Defense;
			return true;
		}

		if (bItems && Graph.GetNode<FKzDefenseNode_ItemDefense>(Node) && ResolveItems(Context, OutDefense))
		{
			return true;
		}

		const FKzDefenseNode* Current = Graph.GetNode<FKzDefenseNode>(Node);
		FName Fallback;
		const FName Output = Current ? Current->PickOutput(Context, Fallback) : NAME_None;
		const int32 Next = Follow(Graph, Node, Output);
		Node = Next != INDEX_NONE ? Next : Follow(Graph, Node, Fallback);
	}
	return false;
}

bool UKzDefenseGraph::ResolveItems(const FKzDefenseContext& Context, FKzHitDefense& OutDefense)
{
	return Context.Defender && ForEachItemGraph(*Context.Defender, [&Context, &OutDefense](const UKzDefenseGraph& Graph, const FEquippedSlot& Slot)
	{
		if (!Graph.Walk(Context, OutDefense, false))
		{
			return false;
		}
		OutDefense.Item = Slot.Instance.ItemDef;
		OutDefense.Component = Slot.Instance.SpawnedActor ? Slot.Instance.SpawnedActor->GetRootComponent() : Slot.Instance.SpawnedComponent.Get();
		return true;
	});
}

#if WITH_EDITOR
const UScriptStruct* UKzDefenseGraph::GetNodeStruct() const
{
	return FKzDefenseNode::StaticStruct();
}

bool UKzDefenseGraph::GetRequiredEntries(TArray<FName>& OutEntries) const
{
	OutEntries.Add(EntryName);
	return true;
}

const UScriptStruct* UKzDefenseGraph::GetRequiredEntryStruct() const
{
	return FKzDefenseNode_Entry::StaticStruct();
}
#endif