// Copyright 2026 kirzo

#include "Interaction/KzHoldProfile.h"
#include "Interaction/KzInteractableComponent.h"
#include "Interaction/KzTransportableComponent.h"

FKzHoldPose::FKzHoldPose()
{
	Pose.AddContextProperty<AActor*>(TEXT("Owner"));
	Pose.AddContextProperty<UKzTransportableComponent*>(TEXT("Self"));
	Pose.AddContextProperty<AActor*>(TEXT("Holder"));
	Pose.AddContextProperty<UKzInteractableComponent*>(TEXT("Interactable"));
}

const FKzHoldPose& UKzHoldProfile::GetPose(FGameplayTag Style) const
{
	const FKzHoldPose* Pose = Style.IsValid() ? Styles.Find(Style) : nullptr;
	return Pose ? *Pose : Default;
}