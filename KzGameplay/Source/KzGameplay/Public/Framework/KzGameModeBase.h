// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "KzGameModeBase.generated.h"

/** Spawns the player at the current checkpoint. A game mode that can't inherit from it calls UKzCheckpointSubsystem::ChoosePlayerStart from its own Choose Player Start, as this one does. */
UCLASS()
class KZGAMEPLAY_API AKzGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

protected:
	/** The current checkpoint, if there is one in this map; otherwise a Player Start, as always. */
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
};