// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "KzCinematicModeSettings.generated.h"

/** Cinematic mode settings, under Project Settings -> Plugins -> Kz Cinematic Mode. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Kz Cinematic Mode"))
class KZGAMEPLAY_API UKzCinematicModeSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const UKzCinematicModeSettings* Get() { return GetDefault<UKzCinematicModeSettings>(); }

	/**
	 * Facts each player holds while in cinematic mode, whatever put them in it, such as being in a cinematic: one count added when it
	 * starts and taken back when it ends. Put them under the Transient Fact Roots, so a save or a reload never finds them stuck.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Facts")
	FGameplayTagContainer FactsWhileActive;
};