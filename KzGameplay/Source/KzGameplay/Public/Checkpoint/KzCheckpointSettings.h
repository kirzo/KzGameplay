// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "KzCheckpointSettings.generated.h"

class UKzCheckpointGraph;

/** Checkpoint settings, under Project Settings -> Plugins -> Kz Checkpoints. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Kz Checkpoints"))
class KZGAMEPLAY_API UKzCheckpointSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const UKzCheckpointSettings* Get() { return GetDefault<UKzCheckpointSettings>(); }

	/** The game's checkpoints, their order and what has happened by each: what every Kz Checkpoint placed picks its node from. */
	UPROPERTY(Config, EditAnywhere, Category = "Graph")
	TSoftObjectPtr<UKzCheckpointGraph> Graph;

	/** The fade before the map opens. */
	UPROPERTY(Config, EditAnywhere, Category = "Restart", meta = (ClampMin = "0", Units = "Seconds"))
	float FadeOutTime = 0.5f;

	/** The fade once the player is back. */
	UPROPERTY(Config, EditAnywhere, Category = "Restart", meta = (ClampMin = "0", Units = "Seconds"))
	float FadeInTime = 0.5f;

	UPROPERTY(Config, EditAnywhere, Category = "Restart")
	FLinearColor FadeColor = FLinearColor::Black;

	/** The sound fades with the picture. */
	UPROPERTY(Config, EditAnywhere, Category = "Restart")
	bool bFadeAudio = true;

	/** How long the player waits still for World Partition to load around it before going on anyway. */
	UPROPERTY(Config, EditAnywhere, Category = "Restart", meta = (ClampMin = "0", Units = "Seconds"))
	float MaxStreamingWait = 10.0f;
};