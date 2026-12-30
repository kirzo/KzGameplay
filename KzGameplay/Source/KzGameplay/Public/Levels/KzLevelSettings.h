// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "KzLevelSettings.generated.h"

class UKzLevelGraph;

/** Level Graph settings, under Project Settings -> Plugins -> Kz Levels. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Kz Levels"))
class KZGAMEPLAY_API UKzLevelSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const UKzLevelSettings* Get() { return GetDefault<UKzLevelSettings>(); }

	/** The game's levels and how to get from one to another. Optional: without one the game doesn't use any of this. */
	UPROPERTY(Config, EditAnywhere, Category = "Graph")
	TSoftObjectPtr<UKzLevelGraph> Graph;
};