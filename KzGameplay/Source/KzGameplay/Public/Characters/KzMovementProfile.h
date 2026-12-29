// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "KzMovementProfile.generated.h"

/**
 * How a character on the ground gets to its speed, stops and turns, which is what gives it weight. How fast it goes stays in its walk speeds.
 * A curve without keys leaves its part to the movement component. For several characters to share, or several for one, by its tags.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Movement Profile"))
class KZGAMEPLAY_API UKzMovementProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	UKzMovementProfile();

	/** How fast it speeds up, Y in cm/s², at the speed it already has, X in cm/s: high at 0 leaves at once, low near the top takes its time to get there. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed", meta = (EditCondition = "!bCoast", EditConditionHides))
	FRuntimeFloatCurve Acceleration;

	/** How fast it slows down, Y in cm/s², at the speed it has, X in cm/s: with nothing pressed, over its max speed, or while it coasts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed")
	FRuntimeFloatCurve Braking;

	/** Pressing a direction only steers: it goes on with the speed it came with, whatever its max, until Braking wears it out, such as a slide. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed")
	bool bCoast = false;

	/** How much of gravity slopes give it while it coasts, or take from it uphill: 1 as with no friction, 0 the same as on the flat. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Speed", meta = (ClampMin = "0", EditCondition = "bCoast", EditConditionHides))
	float SlopePush = 1.0f;

	/** How fast the body turns, Y in degrees per second, by its speed, X in cm/s: fast from a standstill, slower at a run, so it arcs. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Turning")
	FRuntimeFloatCurve RotationRate;

	/** Whether it moves where it is pressed, 0, or where its body faces, 1, so it never slides sideways while it turns and speeds up only as it faces the way. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Turning", meta = (ClampMin = "0", ClampMax = "1"))
	float FollowFacing = 1.0f;

	/** How soon its movement takes a new direction: low drifts, as on ice. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Turning", meta = (ClampMin = "0"))
	float Grip = 8.0f;

	/** Pressed back the way it came at a run, it plants its foot, skids to a stop as it turns, and leaves. State.Pivoting meanwhile. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot")
	bool bPivot = false;

	/** How far from the way it goes the direction pressed has to be. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot", meta = (ClampMin = "90", ClampMax = "180", Units = "Degrees", EditCondition = "bPivot", EditConditionHides))
	float PivotAngle = 135.0f;

	/** Slower than this it just turns. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot", meta = (ClampMin = "0", Units = "CentimetersPerSecond", EditCondition = "bPivot", EditConditionHides))
	float PivotMinSpeed = 300.0f;

	/** How long it takes to stop and turn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot", meta = (ClampMin = "0.01", Units = "Seconds", EditCondition = "bPivot", EditConditionHides))
	float PivotDuration = 0.2f;

	/** Share of the speed it came with that it leaves with. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bPivot", EditConditionHides))
	float PivotExitSpeed = 0.6f;

	/** Where the foot is planted, with the ground's physical material, such as the snow it kicks up. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pivot", meta = (Categories = "GameplayCue", EditCondition = "bPivot", EditConditionHides))
	FGameplayTag PivotCue;

	/** Running into a pawn, it keeps going and shoves it to the side. Only those a hit would land on: friends and who defends stop it, as walls do. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pushing")
	bool bPushPawnsAside = false;

	/** Slower than this, pawns stop it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pushing", meta = (ClampMin = "0", Units = "CentimetersPerSecond", EditCondition = "bPushPawnsAside", EditConditionHides))
	float PushMinSpeed = 400.0f;

	/** Share of its speed each pawn takes from it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pushing", meta = (ClampMin = "0", ClampMax = "1", EditCondition = "bPushPawnsAside", EditConditionHides))
	float PushSpeedLoss = 0.25f;

	/** How each pawn reacts. None: it is only moved. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Pushing", meta = (Categories = "Reaction", EditCondition = "bPushPawnsAside", EditConditionHides))
	FGameplayTag PushReaction;

	/** How much the mesh leans into its turns, forward as it speeds up and back as it brakes: 1 as far as it takes to keep its balance, 0 stays upright. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "1"))
	float Lean = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lean", meta = (ClampMin = "0", ClampMax = "45", Units = "Degrees", EditCondition = "Lean > 0", EditConditionHides))
	float MaxLean = 10.0f;

	/** The curve at X, or Default if it has no keys. */
	static float Evaluate(const FRuntimeFloatCurve& Curve, float X, float Default);
};