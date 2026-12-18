// Copyright 2026 kirzo

#include "Checkpoint/KzCheckpointGraph.h"
#include "Checkpoint/KzCheckpointSettings.h"

#define LOCTEXT_NAMESPACE "KzCheckpointGraph"

namespace
{
	FString GetLeaf(const FString& Label)
	{
		int32 Dot = INDEX_NONE;
		return Label.FindLastChar(TEXT('.'), Dot) ? Label.RightChop(Dot + 1) : Label;
	}

	/** The nodes linking to each node. */
	TArray<TArray<int32>> GetPrevious(const FKzGraphData& Data)
	{
		TArray<TArray<int32>> Previous;
		Previous.SetNum(Data.NumNodes());
		for (int32 Node = 0; Node < Data.NumNodes(); ++Node)
		{
			for (int32 Output = 0; Output < Data.NumOutputs(Node); ++Output)
			{
				for (const FKzGraphLink& Link : Data.GetLinks(Node, Output))
				{
					Previous[Link.Node].AddUnique(Node);
				}
			}
		}
		return Previous;
	}
}

FText FKzCheckpointNode::GetPlaceName() const
{
	return DisplayName.IsEmpty() ? FText::FromString(GetLeaf(Label)) : DisplayName;
}

const UKzCheckpointGraph* UKzCheckpointGraph::Get()
{
	return UKzCheckpointSettings::Get()->Graph.LoadSynchronous();
}

const FKzCheckpointNode* UKzCheckpointGraph::FindCheckpoint(const FGuid& ID) const
{
	const int32 Node = GetData().FindNode(ID);
	return Node != INDEX_NONE ? GetData().GetNode<FKzCheckpointNode>(Node) : nullptr;
}

void UKzCheckpointGraph::GatherFacts(const FGuid& ID, bool bBefore, TMap<FGameplayTag, int32>& OutFacts) const
{
	const FKzGraphData& GraphData = GetData();
	const int32 Start = GraphData.FindNode(ID);
	if (Start == INDEX_NONE)
	{
		return;
	}

	const TArray<TArray<int32>> Previous = bBefore ? GetPrevious(GraphData) : TArray<TArray<int32>>();
	TArray<int32> Open = { Start };
	TSet<int32> Seen = { Start };
	while (!Open.IsEmpty())
	{
		const int32 Node = Open.Pop();
		if (const FKzCheckpointNode* Checkpoint = GraphData.GetNode<FKzCheckpointNode>(Node))
		{
			for (const TPair<FGameplayTag, int32>& Fact : Checkpoint->Facts)
			{
				int32& Count = OutFacts.FindOrAdd(Fact.Key);
				Count = FMath::Max(Count, Fact.Value);
			}
		}
		if (bBefore)
		{
			for (const int32 Before : Previous[Node])
			{
				if (!Seen.Contains(Before))
				{
					Seen.Add(Before);
					Open.Add(Before);
				}
			}
		}
	}
}

#if WITH_EDITOR
FText FKzCheckpointNode::GetTitle() const
{
	return Label.IsEmpty() ? FText::GetEmpty() : FText::FromString(GetLeaf(Label));
}

FText FKzCheckpointNode::GetSubtitle() const
{
	int32 Dot = INDEX_NONE;
	return Label.FindLastChar(TEXT('.'), Dot) ? FText::FromString(Label.Left(Dot).Replace(TEXT("."), TEXT(" \u203A "))) : FText::GetEmpty();
}

FLinearColor FKzCheckpointNode::GetColor() const
{
	return FLinearColor::FromSRGBColor(FColor(180, 88, 31));
}

FSlateIcon FKzCheckpointNode::GetIcon() const
{
	return FSlateIcon(TEXT("KzGameplayEditorStyle"), TEXT("ClassIcon.KzCheckpoint"));
}

void FKzCheckpointNode::GetSearchTexts(TArray<FText>& OutTexts) const
{
	OutTexts.Add(FText::FromString(Label));
	OutTexts.Add(DisplayName);
	for (const TPair<FGameplayTag, int32>& Fact : Facts)
	{
		OutTexts.Add(FText::FromName(Fact.Key.GetTagName()));
	}
}

void FKzCheckpointNode::Validate(TArray<FKzValidationIssue>& OutIssues) const
{
	if (Label.IsEmpty())
	{
		OutIssues.Add(FKzValidationIssue(EKzValidationSeverity::Error, LOCTEXT("NoLabel", "A checkpoint has no Label."), NAME_None));
	}
}

const UScriptStruct* UKzCheckpointGraph::GetNodeStruct() const
{
	return FKzCheckpointGraphNode::StaticStruct();
}

void UKzCheckpointGraph::ValidateGraph(const FKzGraphData& InData, TArray<FKzValidationIssue>& OutIssues) const
{
	TSet<FString> Labels;
	for (int32 Node = 0; Node < InData.NumNodes(); ++Node)
	{
		const FKzCheckpointNode* Checkpoint = InData.GetNode<FKzCheckpointNode>(Node);
		if (!Checkpoint || Checkpoint->Label.IsEmpty())
		{
			continue;
		}
		if (Labels.Contains(Checkpoint->Label))
		{
			OutIssues.Add(FKzValidationIssue::WithContextId(EKzValidationSeverity::Error, FText::Format(LOCTEXT("DuplicateLabel", "Two checkpoints are {0}."), FText::FromString(Checkpoint->Label)), NAME_None, InData.GetNodeGuid(Node)));
		}
		else
		{
			Labels.Add(Checkpoint->Label);
		}
	}

	// Depth-first: a link back to a node still open closes a loop, and no checkpoint can come before itself.
	TArray<uint8> State;
	State.Init(0, InData.NumNodes());
	TFunction<void(int32)> Visit = [&](int32 Node)
	{
		State[Node] = 1;
		for (int32 Output = 0; Output < InData.NumOutputs(Node); ++Output)
		{
			for (const FKzGraphLink& Link : InData.GetLinks(Node, Output))
			{
				if (State[Link.Node] == 1)
				{
					OutIssues.Add(FKzValidationIssue::WithContextId(EKzValidationSeverity::Error, LOCTEXT("Loop", "The links make a loop: a checkpoint can't come before itself."), NAME_None, InData.GetNodeGuid(Link.Node)));
				}
				else if (State[Link.Node] == 0)
				{
					Visit(Link.Node);
				}
			}
		}
		State[Node] = 2;
	};
	for (int32 Node = 0; Node < InData.NumNodes(); ++Node)
	{
		if (State[Node] == 0)
		{
			Visit(Node);
		}
	}
}
#endif

#undef LOCTEXT_NAMESPACE