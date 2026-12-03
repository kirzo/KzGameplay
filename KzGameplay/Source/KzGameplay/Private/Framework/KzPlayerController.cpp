// Copyright 2026 kirzo

#include "Framework/KzPlayerController.h"
#include "Characters/KzCharacter.h"

void AKzPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (AKzCharacter* KzCharacter = Cast<AKzCharacter>(InPawn))
	{
		KzCharacter->OnDied.AddUniqueDynamic(this, &ThisClass::ReceivePawnDied);
	}
}

void AKzPlayerController::OnUnPossess()
{
	if (AKzCharacter* KzCharacter = Cast<AKzCharacter>(GetPawn()))
	{
		KzCharacter->OnDied.RemoveDynamic(this, &ThisClass::ReceivePawnDied);
	}

	Super::OnUnPossess();
}