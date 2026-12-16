// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "KzReactionDirections.generated.h"

/**
 * How a character faces the blows it reacts to, as the Source Object of its hit reaction ability in a capability set. Each value it overrides takes
 * the place of the ability's own.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Reaction Directions"))
class KZGAMEPLAY_API UKzReactionDirections : public UDataAsset
{
	GENERATED_BODY()

public:
	UKzReactionDirections();

	UPROPERTY(EditAnywhere, Category = "Direction", meta = (InlineEditConditionToggle))
	bool bOverrideDirections = false;

	/**
	 * The sides a blow can come in from, by the way each faces from the avatar (X forward, Y right, Z up). The closest to where the blow comes from goes
	 * in the animation's context. Without one facing up or down, only where it comes from along the ground counts.
	 */
	UPROPERTY(EditAnywhere, Category = "Direction", meta = (EditCondition = "bOverrideDirections", Categories = "Direction", ForceInlineRow))
	TMap<FGameplayTag, FVector> Directions;

	UPROPERTY(EditAnywhere, Category = "Direction", meta = (InlineEditConditionToggle))
	bool bOverrideMaxTurn = false;

	/** How far the avatar turns as it starts reacting, for the blow to come in squarely from its side. With only front and back, 90 always turns it square. */
	UPROPERTY(EditAnywhere, Category = "Direction", meta = (EditCondition = "bOverrideMaxTurn", ClampMin = "0", ClampMax = "180", Units = "Degrees"))
	float MaxTurn = 45.0f;

	UPROPERTY(EditAnywhere, Category = "Direction", meta = (InlineEditConditionToggle))
	bool bOverrideFaceInstigator = false;

	/**
	 * Reactions, and their children, that turn the avatar all the way round to face whoever caused them, such as Reaction.Block, whatever Max Turn
	 * says. The side ahead goes in the animation's context.
	 */
	UPROPERTY(EditAnywhere, Category = "Direction", meta = (EditCondition = "bOverrideFaceInstigator", Categories = "Reaction"))
	FGameplayTagContainer FaceInstigator;

	UPROPERTY(EditAnywhere, Category = "Direction", meta = (InlineEditConditionToggle))
	bool bOverrideTurnTime = false;

	/** How long that turn takes; zero turns at once. */
	UPROPERTY(EditAnywhere, Category = "Direction", meta = (EditCondition = "bOverrideTurnTime", ClampMin = "0", Units = "Seconds"))
	float TurnTime = 0.1f;
};