// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "Engine/DataAsset.h"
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

	/** The curve at X, or Default if it has no keys. */
	static float Evaluate(const FRuntimeFloatCurve& Curve, float X, float Default);
};