// Copyright 2026 kirzo

#include "KzAIController.h"
#include "StateTree/KzStateTreeComponent.h"
#include "Navigation/KzPathFollowingComponent.h"
#include "Abilities/KzAbilitySystemComponent.h"
#include "Characters/KzCharacterTags.h"
#include "Factions/KzFactionComponent.h"
#include "Sensors/KzSensorTags.h"
#include "Kismet/KzSystemLibrary.h"
#include "KzAITags.h"
#include "AbilitySystemGlobals.h"

AKzAIController::AKzAIController(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UKzPathFollowingComponent>(TEXT("PathFollowingComponent")))
{
	StateTreeComponent = CreateDefaultSubobject<UKzStateTreeComponent>(TEXT("StateTreeComponent"));
	FactionComponent = CreateDefaultSubobject<UKzFactionComponent>(TEXT("FactionComponent"));

	// The tree usually comes from the pawn, which may have started it already: the logic starts once, in OnPossess
	bStartAILogicOnPossess = false;
	bStopAILogicOnUnposses = true;
	StateTreeComponent->SetStartLogicAutomatically(false);
}

void AKzAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	PawnAbilitySystem = Cast<UKzAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InPawn));
	if (PawnAbilitySystem.IsValid())
	{
		PawnAbilitySystem->OnGameplayEvent.AddUniqueDynamic(this, &ThisClass::HandlePawnGameplayEvent);
	}

	PerceptionSensor = UKzSystemLibrary::FindComponentByGameplayTag<UKzSensorComponent>(InPawn, KzTags::Sensor::Perception);
	if (UKzSensorComponent* Sensor = PerceptionSensor.Get())
	{
		Sensor->OnObjectBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleSenseBegin);
		Sensor->OnObjectEndOverlap.AddUniqueDynamic(this, &ThisClass::HandleSenseEnd);
		bActivatedPerception = !Sensor->IsActive();
		Sensor->Activate();
	}

	// A tree set on the controller itself; without one this does nothing
	if (!StateTreeComponent->IsRunning())
	{
		StateTreeComponent->StartLogic();
	}

	if (PawnAbilitySystem.IsValid())
	{
		PawnAbilitySystem->RegisterGameplayTagEvent(KzTags::Character::State_Acting, EGameplayTagEventType::NewOrRemoved).AddUObject(this, &ThisClass::HandleActingChanged);
		HandleActingChanged(KzTags::Character::State_Acting, PawnAbilitySystem->GetTagCount(KzTags::Character::State_Acting));
	}
}

void AKzAIController::OnUnPossess()
{
	if (PawnAbilitySystem.IsValid())
	{
		PawnAbilitySystem->OnGameplayEvent.RemoveDynamic(this, &ThisClass::HandlePawnGameplayEvent);
		PawnAbilitySystem->RegisterGameplayTagEvent(KzTags::Character::State_Acting, EGameplayTagEventType::NewOrRemoved).RemoveAll(this);
		HandleActingChanged(KzTags::Character::State_Acting, 0);
	}
	PawnAbilitySystem.Reset();

	if (UKzSensorComponent* Sensor = PerceptionSensor.Get())
	{
		Sensor->OnObjectBeginOverlap.RemoveDynamic(this, &ThisClass::HandleSenseBegin);
		Sensor->OnObjectEndOverlap.RemoveDynamic(this, &ThisClass::HandleSenseEnd);
		if (bActivatedPerception)
		{
			Sensor->Deactivate();
		}
	}
	PerceptionSensor.Reset();
	bActivatedPerception = false;

	Super::OnUnPossess();
}

void AKzAIController::HandleActingChanged(const FGameplayTag Tag, int32 NewCount)
{
	const bool bActing = NewCount > 0;
	if (bActing == bPausedByActing)
	{
		return;
	}

	bPausedByActing = bActing;
	UPathFollowingComponent* Path = GetPathFollowingComponent();
	if (bActing)
	{
		StateTreeComponent->PauseLogic(TEXT("Acting in a sequence"));
		Path->PauseMove(FAIRequestID::CurrentRequest, EPathFollowingVelocityMode::Reset);
	}
	else
	{
		StateTreeComponent->ResumeLogic(TEXT("Acting in a sequence"));
		Path->ResumeMove(FAIRequestID::CurrentRequest);
	}
}

void AKzAIController::HandlePawnGameplayEvent(const FGameplayTag& Tag, FGameplayEventData EventData)
{
	StateTreeComponent->SendStateTreeEvent(Tag, FConstStructView::Make(EventData));
}

void AKzAIController::HandleSenseBegin(const FKzOverlapResult& OverlapInfo)
{
	StateTreeComponent->SendStateTreeEvent(KzTags::AI::Sense_Begin, FConstStructView::Make(OverlapInfo));
}

void AKzAIController::HandleSenseEnd(const FKzOverlapResult& OverlapInfo)
{
	StateTreeComponent->SendStateTreeEvent(KzTags::AI::Sense_End, FConstStructView::Make(OverlapInfo));
}