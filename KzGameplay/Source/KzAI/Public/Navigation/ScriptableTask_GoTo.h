// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "ScriptableTasks/ScriptableTask.h"
#include "Sensors/KzSensorComponent.h"
#include "ScriptableTask_GoTo.generated.h"

class AAIController;
class AController;
class APawn;
class UAbilitySystemComponent;
class UAITask_MoveTo;
struct FGameplayEventData;
namespace EPathFollowingResult { enum Type : int; }

/**
 * Sends a pawn driven by an AI to a place before it does anything else, such as out of its spawn point and into the fight. Its StateTree waits,
 * paused, and goes on with whatever it was told meanwhile. The walk ends on arrival, but also once the pawn perceives a hostile, is hit or
 * dies, or can't go on.
 */
UCLASS(DisplayName = "Go To", meta = (TaskCategory = "AI|Movement"))
class KZAI_API UScriptableTask_GoTo : public UScriptableTask
{
	GENERATED_BODY()

public:
	/** Who goes, such as the actor a spawn point spawned. */
	UPROPERTY(EditAnywhere, Category = "Go To", meta = (ScriptableContext))
	TObjectPtr<AActor> Actor;

	/** Marks the place, such as a Target Point in the level. */
	UPROPERTY(EditAnywhere, Category = "Go To")
	TObjectPtr<AActor> Destination;

	/** Each goes to a random spot of the navmesh this far around Destination, so several don't pile up. 0 goes to Destination itself. */
	UPROPERTY(EditAnywhere, Category = "Go To", meta = (ClampMin = 0, Units = "Centimeters"))
	float Radius = 200.0f;

	virtual bool IsStoppable() const override { return true; }

protected:
	virtual void BeginTask() override;
	virtual void FinishTask() override;
	virtual void StopTask() override;

#if WITH_EDITOR
	virtual FText GetDisplayTitle() const override;
#endif

private:
	TWeakObjectPtr<APawn> Walker;
	TWeakObjectPtr<UAITask_MoveTo> MoveTask;
	TWeakObjectPtr<UKzSensorComponent> Perception;
	TWeakObjectPtr<UAbilitySystemComponent> AbilitySystem;
	FDelegateHandle HitHandle;
	FDelegateHandle DeadHandle;

	/** Whether the pawn is hostile to an actor. */
	bool IsHostile(const AActor* Other) const;

	/** Stops the walk, if it still goes on, and whatever it was waiting for. The StateTree goes on. */
	void EndWalk();

	void HandleMoveFinished(TEnumAsByte<EPathFollowingResult::Type> Result, AAIController* Controller);
	void HandleHit(FGameplayTag Tag, const FGameplayEventData* Payload);
	void HandleDeadTag(const FGameplayTag Tag, int32 Count);

	UFUNCTION()
	void HandleSensed(const FKzOverlapResult& OverlapInfo);

	UFUNCTION()
	void HandleControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);
};