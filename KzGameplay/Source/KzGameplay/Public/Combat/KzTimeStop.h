// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Curves/CurveFloat.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "Math/Interval.h"
#include "KzTimeStop.generated.h"

class AActor;

/** Who a Hit Stop held, before Affects took its place: only to load what was saved with it. */
UENUM()
enum class EKzHitStopScope : uint8
{
	InstigatorAndReceiver,
	Receiver,
	Instigator,

	/** Nothing saved, nothing to carry over. */
	Unset
};

/**
 * Time stopped or slowed by a hit, for attacks to share: who it slows, how long, how it lets go, when it starts, and whether each impact sets it off
 * again.
 */
UCLASS(BlueprintType, meta = (DisplayName = "Time Stop"))
class KZGAMEPLAY_API UKzTimeStop : public UDataAsset
{
	GENERATED_BODY()

public:
	/** How long it lasts once started. An attack can set its own. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Time Stop", meta = (ClampMin = "0", Units = "Seconds"))
	float Duration = 0.1f;

	/** The speed along the way: X from 0 to 1 through Duration, Y from 0, Time Dilation's Min, to 1, its Max. Without keys, the Min to the end. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Time Stop")
	FRuntimeFloatCurve Curve;

	/** The speed at the curve's 0, Min, and at its 1, Max: 0 is frozen, 1 normal speed. The curve stays within them even past 0 or 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Time Stop")
	FFloatInterval TimeDilation = FFloatInterval(0.0f, 1.0f);

	/** How long after the hit it starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Time Stop", meta = (ClampMin = "0", Units = "Seconds"))
	float Delay = 0.0f;

	/** Every impact of an attack sets it off. Off, only the attack's first impact does, with all it hits in that instant. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Time Stop")
	bool bRepeatInAttack = true;

	/** Who dealt the hit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affects", meta = (DisplayName = "Instigator"))
	bool bAffectsInstigator = true;

	/** Who took it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affects", meta = (DisplayName = "Receivers"))
	bool bAffectsReceivers = true;

	/**
	 * The rest of the game, the camera and the interface aside. On, the whole world slows down, counting real time so the slowdown does not stretch
	 * itself, and an Instigator or Receivers left out keep their speed. Off, only those above are held, counting the world's time.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affects", meta = (DisplayName = "Everyone Else"))
	bool bAffectsEveryoneElse = false;

	/**
	 * Abilities with any of these among their Asset Tags let go of whoever activates them, such as Ability.Kind.Defense for a dodge out of it, while
	 * the rest stay slowed. Empty, nothing does.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Affects")
	FGameplayTagContainer CancelableBy;

	/** Slows Instigator, Receivers and the rest of the world as Affects says, for InDuration. */
	void Apply(AActor* Instigator, TConstArrayView<AActor*> Receivers, float InDuration) const;

	virtual void PostLoad() override;

private:
	UPROPERTY()
	EKzHitStopScope Scope_DEPRECATED = EKzHitStopScope::Unset;
};

/** What a Slow Motion asset was: a Time Stop over everyone. Kept so they load with the defaults they were saved against; create Time Stops instead. */
UCLASS(HideDropdown, meta = (DisplayName = "Slow Motion (Old)"))
class KZGAMEPLAY_API UKzSlowMotion : public UKzTimeStop
{
	GENERATED_BODY()

public:
	UKzSlowMotion();
};

/** The Time Stop a hit sets off, with its own duration if it overrides the asset's. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzTimeStops
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Time Stop", meta = (DisplayThumbnail = "false"))
	TObjectPtr<const UKzTimeStop> TimeStop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Time Stop", meta = (InlineEditConditionToggle))
	bool bOverrideDuration = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Time Stop", meta = (EditCondition = "bOverrideDuration", ClampMin = "0", Units = "Seconds"))
	float Duration = 0.1f;

	float GetDuration() const { return bOverrideDuration ? Duration : TimeStop ? TimeStop->Duration : 0.0f; }

	void PostSerialize(const FArchive& Ar);

private:
	UPROPERTY()
	TObjectPtr<const UKzTimeStop> HitStop_DEPRECATED;

	UPROPERTY()
	bool bOverrideHitStopDuration_DEPRECATED = false;

	UPROPERTY()
	float HitStopDuration_DEPRECATED = 0.1f;

	UPROPERTY()
	TObjectPtr<const UKzTimeStop> SlowMotion_DEPRECATED;

	UPROPERTY()
	bool bOverrideSlowMotionDuration_DEPRECATED = false;

	UPROPERTY()
	float SlowMotionDuration_DEPRECATED = 0.5f;
};

template<>
struct TStructOpsTypeTraits<FKzTimeStops> : public TStructOpsTypeTraitsBase2<FKzTimeStops>
{
	enum
	{
		WithPostSerialize = true
	};
};