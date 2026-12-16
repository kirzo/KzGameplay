// Copyright 2026 kirzo

#include "Combat/KzReactionDirections.h"
#include "Combat/KzCombatTags.h"

UKzReactionDirections::UKzReactionDirections()
{
	Directions.Add(KzTags::Combat::Direction_Front, FVector::ForwardVector);
	Directions.Add(KzTags::Combat::Direction_Back, FVector::BackwardVector);
	Directions.Add(KzTags::Combat::Direction_Right, FVector::RightVector);
	Directions.Add(KzTags::Combat::Direction_Left, FVector::LeftVector);
}