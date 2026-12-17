// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "Factions/KzFactionSettings.h"
#include "Pooling/KzActorPoolSubsystem.h"
#include "Scoring/KzTargetScoringProfile.h"
#include "KzLookAtComponent.generated.h"

class UKzSensorComponent;

/**
 * Where the owner's head looks: the target of the request with the highest priority, brought within the limits and smoothed. It moves no
 * bones: an Anim Blueprint's Look At nodes take Location and Alpha through its Component Property Map. Past a limit, the head stays at it.
 *
 * Cosmetic: each machine runs it from the requests it gets.
 */
UCLASS(ClassGroup = (KzGameplay), meta = (BlueprintSpawnableComponent, DisplayName = "Look At"))
class KZGAMEPLAY_API UKzLookAtComponent : public UActorComponent, public IKzPoolable
{
	GENERATED_BODY()

public:
	UKzLookAtComponent();

	/** Socket or bone of the eyes on the owner's mesh: where it looks from, and where others with a Look At look at it. */
	UPROPERTY(EditAnywhere, Category = "Look At")
	FName EyesSocket = TEXT("head");

	/** How far the head turns to either side of where the owner faces. */
	UPROPERTY(EditAnywhere, Category = "Look At|Limits", meta = (ClampMin = 0, ClampMax = 180, Units = "Degrees"))
	float MaxYaw = 70.0f;

	UPROPERTY(EditAnywhere, Category = "Look At|Limits", meta = (ClampMin = 0, ClampMax = 90, Units = "Degrees"))
	float MaxPitchUp = 30.0f;

	UPROPERTY(EditAnywhere, Category = "Look At|Limits", meta = (ClampMin = 0, ClampMax = 90, Units = "Degrees"))
	float MaxPitchDown = 40.0f;

	/** How quickly the head follows its target: higher is snappier, 0 is at once. */
	UPROPERTY(EditAnywhere, Category = "Look At", meta = (ClampMin = 0))
	float TurnSpeed = 8.0f;

	/** Seconds to blend in, and out when there is nothing to look at. */
	UPROPERTY(EditAnywhere, Category = "Look At", meta = (ClampMin = 0, Units = "Seconds"))
	float BlendTime = 0.3f;

	/** While the owner has a tag, Alpha goes no higher than its weight: 0 turns it off, such as while dead; a little keeps some of it. The lowest applies. */
	UPROPERTY(EditAnywhere, Category = "Look At", meta = (ClampMin = 0, ClampMax = 1))
	TMap<FGameplayTag, float> WeightByTag;

	/**
	 * Looks at the best of what the owner sees with its Sensor.Perception sensor, while a controller has it on, and keeps it until another
	 * scores clearly better. Only within Max Yaw: it doesn't look behind.
	 */
	UPROPERTY(EditAnywhere, Category = "Look At|Perceived")
	bool bLookAtPerceived = false;

	/** How the owner must see one to look at it. */
	UPROPERTY(EditAnywhere, Category = "Look At|Perceived", meta = (EditCondition = "bLookAtPerceived", EditConditionHides))
	EKzAttitude PerceivedAttitude = EKzAttitude::Hostile;

	UPROPERTY(EditAnywhere, Category = "Look At|Perceived", meta = (EditCondition = "bLookAtPerceived", EditConditionHides, ClampMin = 0, Units = "Centimeters"))
	float PerceivedMaxDistance = 1000.0f;

	/** Which one is best, such as the nearest and most in front. Empty, it keeps the first it sees. */
	UPROPERTY(EditAnywhere, Category = "Look At|Perceived", meta = (EditCondition = "bLookAtPerceived", EditConditionHides))
	FKzTargetScoringProfile PerceivedScoring;

	UPROPERTY(EditAnywhere, Category = "Look At|Perceived", meta = (EditCondition = "bLookAtPerceived", EditConditionHides))
	int32 PerceivedPriority = 0;

	/** Where the head looks, in world space. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Look At")
	FVector Location = FVector::ZeroVector;

	/** How much it looks, from 0 to 1. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Look At")
	float Alpha = 0.0f;

	/**
	 * Looks at Target for Source, in place of what Source asked before, until Source removes it; no Target removes it. Without a Socket on
	 * the target's mesh it looks at the target's eyes: those of its Look At, or else its eyes view point.
	 */
	UFUNCTION(BlueprintCallable, Category = "Look At", meta = (DefaultToSelf = "Source"))
	void AddLookAt(UObject* Source, AActor* Target, FName Socket = NAME_None, int32 Priority = 0);

	UFUNCTION(BlueprintCallable, Category = "Look At", meta = (DefaultToSelf = "Source"))
	void RemoveLookAt(UObject* Source);

	UFUNCTION(BlueprintPure, Category = "Look At")
	FVector GetEyesLocation() const;

	/** Caps Alpha at Weight, such as for part of an animation. Each add takes its own remove. */
	void AddWeightLimit(const UObject* Source, float Weight);
	void RemoveWeightLimit(const UObject* Source);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void OnAcquiredFromPool_Implementation() override;
	virtual void OnReleasedToPool_Implementation() override;

private:
	friend class FKzLookAtDebuggerCategory;

	struct FRequest
	{
		TWeakObjectPtr<UObject> Source;
		TWeakObjectPtr<AActor> Target;
		FName Socket;
		int32 Priority = 0;
	};

	struct FWeightLimit
	{
		TWeakObjectPtr<const UObject> Source;
		float Weight = 1.0f;
	};

	TArray<FRequest> Requests;
	TArray<FWeightLimit> WeightLimits;

	/** Relative to where the owner faces. */
	float Yaw = 0.0f;
	float Pitch = 0.0f;
	float Distance = 100.0f;

	TWeakObjectPtr<UKzSensorComponent> PerceptionSensor;
	TWeakObjectPtr<AActor> PerceivedTarget;

	/** The one it looks at: the highest priority and, among equals, the latest. */
	const FRequest* GetRequest() const;

	void UpdatePerceived();
	float ScorePerceived(const AActor* Actor) const;
	float GetWeight() const;
	static FVector GetTargetPoint(const FRequest& Request);
};