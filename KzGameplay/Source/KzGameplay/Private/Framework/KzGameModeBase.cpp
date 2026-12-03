// Copyright 2026 kirzo

#include "Framework/KzGameModeBase.h"
#include "Checkpoint/KzCheckpointSubsystem.h"

AActor* AKzGameModeBase::ChoosePlayerStart_Implementation(AController* Player)
{
	UKzCheckpointSubsystem* Checkpoints = UKzCheckpointSubsystem::Get(this);
	AActor* Checkpoint = Checkpoints ? Checkpoints->ChoosePlayerStart(Player) : nullptr;
	return Checkpoint ? Checkpoint : Super::ChoosePlayerStart_Implementation(Player);
}