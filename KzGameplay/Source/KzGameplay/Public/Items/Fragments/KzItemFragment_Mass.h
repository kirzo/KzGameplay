// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Items/KzItemFragment.h"
#include "KzItemFragment_Mass.generated.h"

/** What the item weighs on whoever carries it. KzGameplay only keeps the number: the game reads it wherever it weighs what a character carries. */
UCLASS(ClassGroup = "Physics", DisplayName = "Mass")
class KZGAMEPLAY_API UKzItemFragment_Mass : public UKzItemFragment
{
	GENERATED_BODY()

public:
	/** Kg of each one in the stack. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mass", meta = (ClampMin = 0, Units = "kg"))
	float Mass = 0.0f;
};