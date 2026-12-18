// Copyright 2026 kirzo

#include "Facts/KzFactWatcherComponent.h"
#include "Facts/KzFactSubsystem.h"
#include "Save/KzSaveComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"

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

	// A frame later, every actor that began with it has: what the rules act on is ready, whatever order they began in.
	GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateUObject(this, &ThisClass::FirstEvaluate));
}

void UKzFactWatcherComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UKzFactSubsystem* Facts = UKzFactSubsystem::Get(this))
	{
		Facts->OnFactChanged.RemoveDynamic(this, &ThisClass::HandleFactChanged);
		Facts->OnFactsReloaded.RemoveDynamic(this, &ThisClass::Evaluate);
	}
	for (FKzFactRule& Rule : Rules)
	{
		Rule.MetAction.Reset();
	}

	Super::EndPlay(EndPlayReason);
}

void UKzFactWatcherComponent::FirstEvaluate()
{
	const UKzSaveComponent* Save = GetOwner()->FindComponentByClass<UKzSaveComponent>();
	bChecked = true;
	EvaluateRules(!(bSkipWhenRestored && Save && Save->bHasBeenRestored));
}

void UKzFactWatcherComponent::Evaluate()
{
	if (bChecked)
	{
		EvaluateRules(true);
	}
}

void UKzFactWatcherComponent::EvaluateRules(bool bRun)
{
	for (FKzFactRule& Rule : Rules)
	{
		const bool bNowMet = FScriptableRequirement::EvaluateRequirement(this, Rule.Requirement);
		if (bNowMet == Rule.bMet)
		{
			continue;
		}

		Rule.bMet = bNowMet;
		if (!bRun)
		{
			continue;
		}
		if (bNowMet)
		{
			Rule.MetAction.Run(this);
		}
		else
		{
			Rule.MetAction.Reset();
		}
	}
}

void UKzFactWatcherComponent::HandleFactChanged(FGameplayTag Fact, int32 OldCount, int32 NewCount)
{
	Evaluate();
}