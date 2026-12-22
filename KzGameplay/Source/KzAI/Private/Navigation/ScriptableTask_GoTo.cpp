// Copyright 2026 kirzo

#include "Navigation/ScriptableTask_GoTo.h"
#include "Combat/KzCombatTags.h"
#include "Factions/KzFactionLibrary.h"
#include "Kismet/KzSystemLibrary.h"
#include "Sensors/KzSensorTags.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "Tasks/AITask_MoveTo.h"

void UScriptableTask_GoTo::BeginTask()
{
	// A loop begins again without finishing
	EndWalk();

	APawn* Pawn = Cast<APawn>(Actor);
	AAIController* Controller = Pawn ? Pawn->GetController<AAIController>() : nullptr;
	if (!Controller || !Destination)
	{
		UE_LOG(LogScriptableTask, Warning, TEXT("Go To: it needs a pawn driven by an AI (it has %s) and a Destination (it has %s)."), *GetNameSafe(Actor), *GetNameSafe(Destination));
		Finish();
		return;
	}

	Walker = Pawn;
	Perception = UKzSystemLibrary::FindComponentByGameplayTag<UKzSensorComponent>(Pawn, KzTags::Sensor::Perception);
	if (UKzSensorComponent* Sensor = Perception.Get())
	{
		if (Sensor->GetOverlapInfos().ContainsByPredicate([this](const FKzOverlapResult& Overlap) { return IsHostile(Overlap.Actor.Get()); }))
		{
			Finish();
			return;
		}
		Sensor->OnObjectBeginOverlap.AddUniqueDynamic(this, &ThisClass::HandleSensed);
	}

	AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
	if (UAbilitySystemComponent* ASC = AbilitySystem.Get())
	{
		HitHandle = ASC->AddGameplayEventTagContainerDelegate(FGameplayTagContainer(KzTags::Combat::Reaction.GetTag()), FGameplayEventTagMulticastDelegate::FDelegate::CreateUObject(this, &ThisClass::HandleHit));
		DeadHandle = ASC->RegisterGameplayTagEvent(KzTags::Combat::State_Dead).AddUObject(this, &ThisClass::HandleDeadTag);
	}

	Pawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::HandleControllerChanged);

	FVector Goal = Destination->GetActorLocation();
	const UNavigationSystemV1* NavSystem = Radius > 0.0f ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()) : nullptr;
	FNavLocation Spot;
	if (NavSystem && NavSystem->GetRandomReachablePointInRadius(Goal, Radius, Spot))
	{
		Goal = Spot.Location;
	}

	// Locking the AI's logic is what pauses its StateTree, until the move ends in any way
	UAITask_MoveTo* Move = UAITask_MoveTo::AIMoveTo(Controller, Goal, nullptr, -1.0f, EAIOptionFlag::Default, EAIOptionFlag::Default, true, /*bLockAILogic*/ true);
	MoveTask = Move;
	Move->OnMoveTaskFinished.AddUObject(this, &ThisClass::HandleMoveFinished);
	Move->ReadyForActivation();

	if (MoveTask.IsValid() && MoveTask->WasMovePartial())
	{
		UE_LOG(LogScriptableTask, Warning, TEXT("Go To: no path takes %s all the way to %s, so it goes as near as it can."), *GetNameSafe(Pawn), *GetNameSafe(Destination));
	}
}

void UScriptableTask_GoTo::FinishTask()
{
	EndWalk();
}

void UScriptableTask_GoTo::StopTask()
{
	EndWalk();
}

bool UScriptableTask_GoTo::IsHostile(const AActor* Other) const
{
	return Other && UKzFactionLibrary::GetAttitude(Walker.Get(), Other) == EKzAttitude::Hostile;
}

void UScriptableTask_GoTo::EndWalk()
{
	if (UKzSensorComponent* Sensor = Perception.Get())
	{
		Sensor->OnObjectBeginOverlap.RemoveDynamic(this, &ThisClass::HandleSensed);
	}
	Perception.Reset();

	if (UAbilitySystemComponent* ASC = AbilitySystem.Get())
	{
		ASC->RemoveGameplayEventTagContainerDelegate(FGameplayTagContainer(KzTags::Combat::Reaction.GetTag()), HitHandle);
		ASC->UnregisterGameplayTagEvent(DeadHandle, KzTags::Combat::State_Dead);
	}
	AbilitySystem.Reset();
	HitHandle.Reset();
	DeadHandle.Reset();

	if (APawn* Pawn = Walker.Get())
	{
		Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::HandleControllerChanged);
	}
	Walker.Reset();

	if (UAITask_MoveTo* Move = MoveTask.Get())
	{
		Move->OnMoveTaskFinished.RemoveAll(this);
		Move->ExternalCancel();
	}
	MoveTask.Reset();
}

void UScriptableTask_GoTo::HandleMoveFinished(TEnumAsByte<EPathFollowingResult::Type> Result, AAIController* Controller)
{
	UE_CLOG(Result != EPathFollowingResult::Success, LogScriptableTask, Warning, TEXT("Go To: %s didn't get to %s: %s."), *GetNameSafe(Walker.Get()), *GetNameSafe(Destination), *UEnum::GetValueAsString(Result));
	Finish();
}

void UScriptableTask_GoTo::HandleHit(FGameplayTag Tag, const FGameplayEventData* Payload)
{
	Finish();
}

void UScriptableTask_GoTo::HandleDeadTag(const FGameplayTag Tag, int32 Count)
{
	if (Count > 0)
	{
		Finish();
	}
}

void UScriptableTask_GoTo::HandleSensed(const FKzOverlapResult& OverlapInfo)
{
	if (IsHostile(OverlapInfo.Actor.Get()))
	{
		Finish();
	}
}

void UScriptableTask_GoTo::HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	Finish();
}

#if WITH_EDITOR
FText UScriptableTask_GoTo::GetDisplayTitle() const
{
	FString DestinationName;
	if (!GetBindingDisplayText(GET_MEMBER_NAME_CHECKED(UScriptableTask_GoTo, Destination), DestinationName))
	{
		DestinationName = Destination ? Destination->GetActorLabel() : TEXT("None");
	}
	return FText::Format(INVTEXT("Go To {0}"), FText::FromString(DestinationName));
}
#endif