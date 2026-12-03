// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "KzSaveSettings.generated.h"

class UKzSaveHeader;

/** Save settings, under Project Settings -> Plugins -> Kz Save. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Kz Save"))
class KZGAMEPLAY_API UKzSaveSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const UKzSaveSettings* Get() { return GetDefault<UKzSaveSettings>(); }

	/** What each slot's header holds for the menus. A child class adds what the game shows, such as its chapter, and fills it in Fill Header. None is Kz Save Header. */
	UPROPERTY(Config, EditAnywhere, Category = "Slots")
	TSoftClassPtr<UKzSaveHeader> HeaderClass;

	/** The slot of what every game of the player shares, such as profile facts. */
	UPROPERTY(Config, EditAnywhere, Category = "Slots")
	FString ProfileSlot = TEXT("Profile");

	/** The files go in a folder named after the player's platform id, such as the SteamID64 for Steam Cloud. Without a platform, as in the editor, they don't. */
	UPROPERTY(Config, EditAnywhere, Category = "Slots")
	bool bPerUserFolder = true;

	/** Autosaves go in this slot name followed by a number. */
	UPROPERTY(Config, EditAnywhere, Category = "Autosave")
	FString AutosaveSlot = TEXT("Autosave");

	/** How many autosave slots take turns; each autosave takes the oldest. */
	UPROPERTY(Config, EditAnywhere, Category = "Autosave", meta = (ClampMin = "1"))
	int32 AutosaveCount = 3;

	/** An autosave this soon after the last one is skipped. 0 never skips. */
	UPROPERTY(Config, EditAnywhere, Category = "Autosave", meta = (ClampMin = "0", Units = "Seconds"))
	float AutosaveMinInterval = 0.0f;

	/** Raise it when what is saved changes, so participants can bring older saves up to date in After Load. */
	UPROPERTY(Config, EditAnywhere, Category = "Versions", meta = (ClampMin = "1"))
	int32 SaveVersion = 1;

	/** Saves of an older version are listed as incompatible and don't load. */
	UPROPERTY(Config, EditAnywhere, Category = "Versions", meta = (ClampMin = "1"))
	int32 MinCompatibleVersion = 1;

	/** Each slot keeps a picture of the game, for a save menu that shows it. */
	UPROPERTY(Config, EditAnywhere, Category = "Thumbnail")
	bool bCaptureThumbnail = false;

	UPROPERTY(Config, EditAnywhere, Category = "Thumbnail", meta = (EditCondition = "bCaptureThumbnail", EditConditionHides))
	FIntPoint ThumbnailSize = FIntPoint(384, 216);

	UPROPERTY(Config, EditAnywhere, Category = "Thumbnail", meta = (ClampMin = "1", ClampMax = "100", EditCondition = "bCaptureThumbnail", EditConditionHides))
	int32 ThumbnailQuality = 85;
};