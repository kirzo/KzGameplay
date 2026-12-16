// Copyright 2026 kirzo

#include "Framework/KzPlayerController.h"
#include "Characters/KzCharacter.h"
#include "Kismet/KzSystemLibrary.h"
#include "Sensors/KzSensorComponent.h"
#include "Sensors/KzSensorTags.h"

void AKzPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (AKzCharacter* KzCharacter = Cast<AKzCharacter>(InPawn))
	{
		KzCharacter->OnDied.AddUniqueDynamic(this, &ThisClass::ReceivePawnDied);
	}

	PerceptionSensor = UKzSystemLibrary::FindComponentByGameplayTag<UKzSensorComponent>(InPawn, KzTags::Sensor::Perception);
	if (UKzSensorComponent* Sensor = PerceptionSensor.Get())
	{
		bActivatedPerception = !Sensor->IsActive();
		Sensor->Activate();
	}
}

void AKzPlayerController::OnUnPossess()
{
	if (AKzCharacter* KzCharacter = Cast<AKzCharacter>(GetPawn()))
	{
		KzCharacter->OnDied.RemoveDynamic(this, &ThisClass::ReceivePawnDied);
	}

	if (UKzSensorComponent* Sensor = PerceptionSensor.Get(); Sensor && bActivatedPerception)
	{
		Sensor->Deactivate();
	}
	PerceptionSensor.Reset();
	bActivatedPerception = false;

	Super::OnUnPossess();
}