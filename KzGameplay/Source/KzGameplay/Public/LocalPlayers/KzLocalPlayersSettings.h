// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "UObject/SoftObjectPtr.h"
#include "KzLocalPlayersSettings.generated.h"

class AGameModeBase;

/** Local co-op joining, under Project Settings -> Plugins -> Kz Local Players. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Kz Local Players"))
class KZGAMEPLAY_API UKzLocalPlayersSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const UKzLocalPlayersSettings* Get() { return GetDefault<UKzLocalPlayersSettings>(); }

	/** The GameModes, their children included, in which a pad can join: the game's, not the menus'. Empty, joining is off and the subsystem isn't created. */
	UPROPERTY(Config, EditAnywhere, Category = "Joining")
	TArray<TSoftClassPtr<AGameModeBase>> JoinGameModes;

	/** Players on this machine, the first one included. The engine caps it too, with the viewport's MaxSplitscreenPlayers. */
	UPROPERTY(Config, EditAnywhere, Category = "Joining", meta = (ClampMin = "1"))
	int32 MaxLocalPlayers = 4;

	/** Pressed on a pad that has no player, they create one for it. */
	UPROPERTY(Config, EditAnywhere, Category = "Joining")
	TArray<FKey> JoinKeys = { EKeys::Gamepad_Special_Right, EKeys::Gamepad_FaceButton_Bottom };

	/** How far beside the first player's pawn a joining player's pawn appears. */
	UPROPERTY(Config, EditAnywhere, Category = "Joining", meta = (ClampMin = "0", Units = "Centimeters"))
	float JoinDistance = 150.0f;
};