// Copyright 2026 kirzo

#include "Facts/KzFactWatcherComponent.h"
#include "Facts/KzFactSubsystem.h"

UKzFactWatcherComponent::UKzFactWatcherComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UKzFactWatcherComponent::BeginPlay()
{
	Super::BeginPlay();

	if (UKzFactSubsystem* Facts = UKzFactSubsystem::Get(this))
	{
		Facts->OnFactChanged.AddDynamic(this, &ThisClass::HandleFactChanged);
		Facts->OnFactsReloaded.AddDynamic(this, &ThisClass::Evaluate);
	}
	Evaluate();
}

void UKzFactWatcherComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UKzFactSubsystem* Facts = UKzFactSubsystem::Get(this))
	{
		Facts->OnFactChanged.RemoveDynamic(this, &ThisClass::HandleFactChanged);
		Facts->OnFactsReloaded.RemoveDynamic(this, &ThisClass::Evaluate);
	}
	MetAction.Reset();

	Super::EndPlay(EndPlayReason);
}

void UKzFactWatcherComponent::Evaluate()
{
	const bool bNowMet = FScriptableRequirement::EvaluateRequirement(this, Requirement);
	if (bNowMet == bMet)
	{
		return;
	}

	bMet = bNowMet;
	if (bMet)
	{
		MetAction.Run(this);
	}
	else
	{
		MetAction.Reset();
	}
}

void UKzFactWatcherComponent::HandleFactChanged(FGameplayTag Fact, int32 OldCount, int32 NewCount)
{
	Evaluate();
}