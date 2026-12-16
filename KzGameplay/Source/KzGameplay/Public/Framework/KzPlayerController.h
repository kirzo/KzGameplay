// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "KzPlayerController.generated.h"

class AKzCharacter;
class UKzSensorComponent;

/**
 * Tells its Blueprint when the character it controls dies, with Pawn Died: the player's death, whatever character it is in.
 * While it drives a pawn, the pawn's Sensor.Perception sensor scans, as with an AI, so it sees the same whoever drives it.
 */
UCLASS()
class KZGAMEPLAY_API AKzPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	/** When the character it controls dies, such as to restart from the last checkpoint. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Death", meta = (DisplayName = "Pawn Died"))
	void ReceivePawnDied(AKzCharacter* DeadCharacter);

private:
	TWeakObjectPtr<UKzSensorComponent> PerceptionSensor;

	/** Whether it turned the sensor on, so it only turns off what it turned on. */
	bool bActivatedPerception = false;
};