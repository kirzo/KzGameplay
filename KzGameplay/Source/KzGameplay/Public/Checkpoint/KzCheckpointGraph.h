// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "KzGraph.h"
#include "KzCheckpointGraph.generated.h"

/** Base of the nodes of a Checkpoint Graph. */
USTRUCT()
struct KZGAMEPLAY_API FKzCheckpointGraphNode : public FKzGraphNode
{
	GENERATED_BODY()
};

/** A checkpoint of the game: where its Label files it, the name its saves take and what has happened by it. */
USTRUCT(meta = (DisplayName = "Checkpoint"))
struct KZGAMEPLAY_API FKzCheckpointNode : public FKzCheckpointGraphNode
{
	GENERATED_BODY()

	/** Where it is filed, by parts with dots, such as Forest.Bridge.Crossing: only to find it, so renaming it breaks nothing. Unique. */
	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	FString Label;

	/** The place's name the saves made here take, such as "Old Bridge". Empty takes the last part of the Label. */
	UPROPERTY(EditAnywhere, Category = "Checkpoint")
	FText DisplayName;

	/** What has happened by here: activating it raises each fact to its count, and so does jumping to it or to any checkpoint after it. */
	UPROPERTY(EditAnywhere, Category = "Checkpoint", meta = (ForceInlineRow))
	TMap<FGameplayTag, int32> Facts;

	FText GetPlaceName() const;

#if WITH_EDITOR
	virtual FText GetTitle() const override;
	virtual FText GetSubtitle() const override;
	virtual FLinearColor GetColor() const override;
	virtual FSlateIcon GetIcon() const override;
	virtual void GetSearchTexts(TArray<FText>& OutTexts) const override;
	virtual void Validate(TArray<FKzValidationIssue>& OutIssues) const override;
#endif
};

/** Which checkpoint of the game's Checkpoint Graph something is. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzCheckpointNodeRef
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Checkpoint")
	FGuid ID;
};

/**
 * Every checkpoint of a game, in order: each node is one, with its Label and the Facts that happen at it, and the links say which comes
 * after which, branches and paths that meet included. The one in Project Settings -> Kz Checkpoints is the game's, and each Kz Checkpoint
 * placed in a level picks its node. Saves keep the node, so moving or remaking the actor breaks none.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Checkpoint Graph"))
class KZGAMEPLAY_API UKzCheckpointGraph : public UKzGraph
{
	GENERATED_BODY()

public:
	/** The game's, from Project Settings -> Kz Checkpoints. */
	static const UKzCheckpointGraph* Get();

	const FKzCheckpointNode* FindCheckpoint(const FGuid& ID) const;

	/** The Facts of the checkpoint, and with bBefore those of every checkpoint before it, each at the highest count among them. */
	void GatherFacts(const FGuid& ID, bool bBefore, TMap<FGameplayTag, int32>& OutFacts) const;

#if WITH_EDITOR
	virtual const UScriptStruct* GetNodeStruct() const override;
	virtual void ValidateGraph(const FKzGraphData& InData, TArray<FKzValidationIssue>& OutIssues) const override;
#endif
};