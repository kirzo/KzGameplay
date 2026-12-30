// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "KzLevelSettings.generated.h"

class UKzLevelGraph;
class UWorld;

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

	/** The map the game stays in while its levels come and go: nearly empty, with the GameMode, the camera and whatever is always there. Playing it starts at the graph's Start Level. */
	UPROPERTY(Config, EditAnywhere, Category = "Graph")
	TSoftObjectPtr<UWorld> PersistentMap;

	/** The fade before the level is left, by a connection with Fade. */
	UPROPERTY(Config, EditAnywhere, Category = "Fade", meta = (ClampMin = "0", Units = "Seconds"))
	float FadeOutTime = 0.5f;

	/** The fade once everyone is in the next level. */
	UPROPERTY(Config, EditAnywhere, Category = "Fade", meta = (ClampMin = "0", Units = "Seconds"))
	float FadeInTime = 0.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Fade")
	FLinearColor FadeColor = FLinearColor::Black;
};