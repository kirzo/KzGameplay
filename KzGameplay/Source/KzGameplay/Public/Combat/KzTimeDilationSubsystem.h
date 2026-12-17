// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Curves/RichCurve.h"
#include "GameplayTagContainer.h"
#include "Math/Interval.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "KzTimeDilationSubsystem.generated.h"

class UKzTimeStop;

/**
 * Slows or freezes single actors for a while, such as both sides of a hit, or the whole world, such as a slow motion, which may spare some actors.
 * Overlapping requests keep the slowest, and the actor or the world gets its own dilation back once they all run out, whoever started them. The timed
 * Gameplay Effects of an actor it slows or spares count their time as the actor does.
 */
UCLASS()
class KZGAMEPLAY_API UKzTimeDilationSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Runs Actor at Dilation of its speed for Duration seconds of the world's time; zero freezes it. */
	UFUNCTION(BlueprintCallable, Category = "Time Dilation")
	void Dilate(AActor* Actor, float Dilation, float Duration);

	/** Holds Actor along Stop's curve, within its Time Dilation, for Duration of the world's time, after its delay. */
	void Hold(AActor* Actor, const UKzTimeStop& Stop, float Duration);

	/**
	 * Slows the whole world along Stop's curve, within its Time Dilation, for Duration of real time, after its delay, so the slowdown does not stretch
	 * itself. Spared keep their speed.
	 */
	void HoldWorld(const UKzTimeStop& Stop, float Duration, TConstArrayView<AActor*> Spared = {});

	/** Slows the whole world to Dilation for as long as Source keeps it on Owner, such as an animation window on its mesh, until cleared. */
	void SetWorldDilation(const UObject* Source, const UObject* Owner, float Dilation);
	void ClearWorldDilation(const UObject* Source, const UObject* Owner);

	/** As an ability with AbilityTags activates, lets go of Actor's holds it cancels and spares Actor from the world's. */
	void Cancel(AActor* Actor, const FGameplayTagContainer& AbilityTags);

	/**
	 * How fast what Tag names on Actor runs against real time, such as Time.MeshShake for its mesh shake: the world's speed and Actor's holds, without
	 * the requests that spare Actor or leave Tag out.
	 */
	float GetDilation(const AActor* Actor, const FGameplayTag& Tag) const;

	/** The speed Curve gives at Time: Range's Min at 0 and its Max at 1, kept within them. Without keys, the Min. */
	static float Evaluate(const FRichCurve& Curve, float Time, const FFloatInterval& Range);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

private:
	struct FRequest
	{
		/** The speeds the curve goes between, at 0 and at 1. Without curve keys, the first for the whole of it. */
		FFloatInterval Range = FFloatInterval(1.0f, 1.0f);

		FRichCurve Curve;

		float Duration = 0.0f;
		float TimeLeft = 0.0f;

		/** Until it runs out, the request slows nothing. */
		float DelayLeft = 0.0f;

		FGameplayTagContainer CancelableBy;

		/** What it leaves at its own pace, such as Time.MeshShake. */
		FGameplayTagContainer Except;

		/** The world's: who it leaves at their own speed. */
		TArray<TWeakObjectPtr<AActor>> Spared;

		float GetDilation() const;

		/** Counts Delta off its delay, then off its time; false once over. */
		bool Advance(float Delta);

		bool Spares(const AActor* Actor) const;
		bool Leaves(const FGameplayTag& Tag) const;
		bool IsCanceledBy(const FGameplayTagContainer& AbilityTags) const;
	};

	struct FDilated
	{
		/** The actor's own dilation, given back at the end. */
		float BaseDilation = 1.0f;

		/** What its own dilation was last multiplied by: under 1 held, over 1 spared. */
		float Factor = 1.0f;

		TArray<FRequest> Requests;
	};

	static FRequest MakeRequest(const UKzTimeStop& Stop, float Duration);

	/** Counts Delta off each request, dropping those over. */
	static void AdvanceRequests(TArray<FRequest>& Requests, float Delta);

	/** The slowest of Requests, without those that spare Actor or leave Tag out. */
	static float GetSlowest(const TArray<FRequest>& Requests, const AActor* Actor = nullptr, const FGameplayTag& Tag = FGameplayTag());

	/** Moves the start of Actor's timed Gameplay Effects by the time it lost or gained against the world over Delta at Factor. */
	static void ShiftEffects(AActor& Actor, float Factor, float Delta);

	FDilated& Track(AActor& Actor);
	void AddRequest(AActor* Actor, FRequest&& Request);

	/** The slowest of the world's requests and windows; for Actor, without those that spare it; for Tag, without those that leave it out. */
	float GetWorldDilation(const AActor* Actor = nullptr, const FGameplayTag& Tag = FGameplayTag()) const;

	/** Sets the world's dilation and every actor's, from its holds and what the world spares it, letting go of those with neither. */
	void Refresh();

	TMap<TWeakObjectPtr<AActor>, FDilated> Actors;

	TArray<FRequest> WorldRequests;
	TMap<TPair<FObjectKey, FObjectKey>, float> WorldDilations;

	/** The world's own dilation while this one dilates it, given back at the end. */
	TOptional<float> BaseWorldDilation;
};