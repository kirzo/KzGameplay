// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Combat/KzCombatTypes.h"
#include "Engine/EngineTypes.h"
#include "GameplayTagContainer.h"
#include "Math/Geometry/KzShapeInstance.h"
#include "Scoring/KzTargetScoringLibrary.h"
#include "Tickable.h"
#include "KzComboInstance.generated.h"

class FKzAnimationPlay;
class UKzAnimationNotifyState;
class UKzAnimNotifyState_ComboWindow;
class UKzAnimNotifyState_HitWindow;
class UKzAnimNotifyState_RotationWindow;
class UKzComboGraph;
class UKzItemDefinition;
class UKzSensorComponent;
class UKzTimeStop;
class USceneComponent;
class USkeletalMeshComponent;
struct FKzComboBranchContext;
struct FKzComboNode_Attack;

/** Who plays a combo, and with what. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzComboContext
{
	GENERATED_BODY()

	/** The mesh the attacks play on, which the avatar's hitboxes hang from. */
	UPROPERTY(BlueprintReadWrite, Category = "Combo")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	/** Who attacks: their database answers By Query animations, their tags pick Switch on Tags cases, and their own attacks never hit them. */
	UPROPERTY(BlueprintReadWrite, Category = "Combo")
	TObjectPtr<AActor> User;

	/** The weapon's item, whose Database fragment answers By Query animations. */
	UPROPERTY(BlueprintReadWrite, Category = "Combo")
	TObjectPtr<const UKzItemDefinition> Item;

	/** The weapon in the world, which its hitboxes hang from: the root of its actor, or the mesh equipment spawned for it. */
	UPROPERTY(BlueprintReadWrite, Category = "Combo")
	TObjectPtr<USceneComponent> Weapon;

	/** The target, for drivers that already know it; it takes the place of the user's Sensor.Targeting sensor. */
	UPROPERTY(BlueprintReadWrite, Category = "Combo")
	TObjectPtr<AActor> Target;

	/**
	 * The user's tags as the combo starts, for the first attack's branches, such as State.Dodging from a dodge that starting the combo already
	 * cancelled. Empty reads them from the user's ability system.
	 */
	UPROPERTY(BlueprintReadWrite, Category = "Combo")
	FGameplayTagContainer StartTags;
};

/** One target an attack weighed: where it was, its score, and what each entry of the combo's Target Scoring added to it. */
struct FKzTargetingCandidate
{
	TWeakObjectPtr<AActor> Actor;
	FVector Location = FVector::ZeroVector;
	double Score = 0.0;
	TArray<FKzTargetScoreBreakdown> Entries;
};

/** An attack's search for a target: where it looked, from where and towards where, whom it weighed and the best of them. */
struct FKzTargetingSearch
{
	FKzShapeInstance Shape;
	FTransform Transform;
	FVector Origin = FVector::ZeroVector;
	FVector Direction = FVector::ZeroVector;
	TArray<FKzTargetingCandidate> Candidates;
	int32 Best = INDEX_NONE;
};

#if WITH_GAMEPLAY_DEBUGGER
/** The last search of a user's attacks, kept for the gameplay debugger: the combo and attack it was for, the target the context gave, and when. */
struct FKzTargetingRecord
{
	FKzTargetingSearch Search;
	bool bSearched = false;
	TWeakObjectPtr<UKzComboGraph> Combo;
	int32 Node = INDEX_NONE;
	TWeakObjectPtr<AActor> GivenTarget;
	double Time = 0.0;
};

/** How far along an attack is, for the combat debug: before its first Hit Window, in one, or past them. */
enum class EKzAttackDebugPhase : uint8
{
	WindingUp,
	Striking,
	Recovering
};
#endif

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKzOnComboHit, const FKzComboHit&, Hit);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKzOnComboEnded, bool, bInterrupted);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FKzOnComboCancelable, bool, bCancelable);

/**
 * One play of a combo: it keeps the count and reads the graph. It plays each attack, turns it to its target, hears its windows, sweeps its hitboxes,
 * and chains the next attack when a press comes inside a Combo Window, or a moment before one opens. Whoever drives it, such as the combo ability,
 * an AI or a Blueprint, starts it, hands it presses, and hears what it hit and when it ended.
 */
UCLASS(BlueprintType)
class KZGAMEPLAY_API UKzComboInstance : public UObject, public FTickableGameObject
{
	GENERATED_BODY()

public:
	/** Starts the combo with the input that started it, playing the attack the Entry leads to for it. Direction is where the input points, for picking the target; zero takes where the user faces. Null when it leads nowhere. */
	UFUNCTION(BlueprintCallable, Category = "Combo")
	static UKzComboInstance* StartCombo(UKzComboGraph* Combo, const FKzComboContext& Context, FGameplayTag Input, FVector Direction);

	/** A press of one of the combo's inputs: chains the attack it leads to inside a Combo Window, or is kept a moment in case one opens. */
	UFUNCTION(BlueprintCallable, Category = "Combo")
	void Press(FGameplayTag Input, FVector Direction);

	/** Stops the attack and ends the combo, interrupted. */
	UFUNCTION(BlueprintCallable, Category = "Combo")
	void Stop(float BlendOut = 0.2f);

	UFUNCTION(BlueprintPure, Category = "Combo")
	bool IsRunning() const { return bRunning; }

	/** Whether a Cancel Window of the attack playing is open to abilities. */
	UFUNCTION(BlueprintPure, Category = "Combo")
	bool IsCancelable() const { return CancelWindows > 0; }

	/** Who the attack playing goes for, if anyone. */
	UFUNCTION(BlueprintPure, Category = "Combo")
	AActor* GetTarget() const { return Target.Get(); }

	UPROPERTY(BlueprintAssignable, Category = "Combo")
	FKzOnComboHit OnHit;

	/** The last attack ended with nothing chained, something cut it, or it was stopped. */
	UPROPERTY(BlueprintAssignable, Category = "Combo")
	FKzOnComboEnded OnEnded;

	/** A Cancel Window open to abilities opened, or the last one closed. */
	UPROPERTY(BlueprintAssignable, Category = "Combo")
	FKzOnComboCancelable OnCancelable;

	virtual UWorld* GetWorld() const override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return bRunning; }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual UWorld* GetTickableGameObjectWorld() const override { return GetWorld(); }
	virtual TStatId GetStatId() const override;

	/**
	 * Where an attack looks for targets: its own shape or else the sensor's, at the sensor's offset from the user and turned with it to Direction,
	 * the direction pressed. False with neither, or when it uses no target.
	 */
	static bool GetTargetingShape(const FKzComboNode_Attack& Attack, const UKzSensorComponent* Sensor, const FTransform& UserTransform, const FVector& Direction, FKzShapeInstance& OutShape, FTransform& OutTransform);

	/** Queries the sensor with the attack's targeting shape turned to Direction and scores what it finds by Scoring, or by distance without entries. */
	static bool SearchTargets(UKzSensorComponent& Sensor, const FKzComboNode_Attack& Attack, const FKzTargetScoringProfile& Scoring, const AActor& User, const FVector& Direction, FKzTargetingSearch& OutSearch);

#if WITH_GAMEPLAY_DEBUGGER
	/** The last search of User's attacks, if it attacked. */
	static const FKzTargetingRecord* FindTargetingRecord(const AActor* User);

	AActor* GetUser() const { return Context.User; }

	/** The attack playing, by its animation's description. */
	FString GetAttackDebugName() const;
	EKzAttackDebugPhase GetAttackDebugPhase() const;
#endif

private:
	/** Plays an attack node in place of the one playing; a node that plays nothing ends the combo. */
	bool PlayAttack(int32 NodeIndex, const FVector& Direction);

	/** Plays the attack the input leads to from the current one, through any branches. False when it leads nowhere. */
	bool Chain(FGameplayTag Input, const FVector& Direction);

	/** What branches choose by now: the latest Combo Window open, whether the attack hit, and the attacker's tags. */
	FKzComboBranchContext MakeBranchContext() const;

	void OnNotify(const UKzAnimationNotifyState* Notify, bool bBegin, float Duration);
	void OnAttackEnded(bool bInterrupted);

	/** Sweeps every hitbox of the attack from where it was to where it is. */
	void SweepHitboxes();

	/** The best target the targeting sensor finds with the attack's shape turned to Direction, or the context's own. */
	AActor* FindTarget(const FVector& Direction) const;

	/**
	 * Turns the attacker towards the target, or the direction pressed, until the first Hit Window opens; an attack with Rotation Windows towards the
	 * target, only in them.
	 */
	void UpdateFacing(float DeltaTime);

	/** Closes in on the target while a Warp Window is open. */
	void UpdateWarp(float DeltaTime);

	/** Opens a Warp Window, or closes the open one with null. Its Height is the window's own, not the instance's. */
	void SetWarp(const UKzAnimationNotifyState* Notify, float Duration);

	/**
	 * Stops time for an impact, the hits of one sweep: the attack's Time Stop, On Kill's if any of them died, and the defending items'.
	 * Those off Repeat In Attack only on the first impact of the attack AttackPlay counts.
	 */
	void StopTime(const FKzComboNode_Attack& Attack, int32 AttackPlay, TConstArrayView<FKzComboHit> Impact);

	void SetCancelWindows(int32 Count);

	/**
	 * Opens or closes a Combo Window, with State.ComboWindow on the attacker while any is open and the window's name while it is, so whoever
	 * drives it knows when a press chains, and which way.
	 */
	void SetComboWindow(const UKzAnimNotifyState_ComboWindow& Window, bool bOpen);

	/** Closes every Combo Window still open, as a new attack or the end of the combo does. */
	void CloseComboWindows();

	void End(bool bInterrupted);

	const FKzComboNode_Attack* GetAttack() const;

	UPROPERTY()
	TObjectPtr<UKzComboGraph> Combo;

	UPROPERTY()
	FKzComboContext Context;

	/** The user's Sensor.Targeting sensor. */
	TWeakObjectPtr<UKzSensorComponent> Sensor;

	TSharedPtr<FKzAnimationPlay> Play;
	int32 Node = INDEX_NONE;
	bool bRunning = false;

	/** The attacker's own time, which stops with it during a Hit Stop. */
	double Clock = 0.0;

	/** The attack playing has hit something. */
	bool bHit = false;

	/** The Combo Windows open, the latest last: a press counts in that one. */
	TArray<TWeakObjectPtr<const UKzAnimNotifyState_ComboWindow>> ComboWindows;
	int32 HitWindows = 0;
	int32 CancelWindows = 0;

	/** The attack playing has Rotation Windows towards the target, and the one open, if any. */
	bool bTurnsInWindows = false;
	TWeakObjectPtr<const UKzAnimNotifyState_RotationWindow> RotationWindow;

	/** The attack playing opened a Hit Window, which ends its turning. */
	bool bOpenedHitWindow = false;

	/** The last Hit Window that opened, whose reaction, damage and tags its hits take. */
	TWeakObjectPtr<const UKzAnimNotifyState_HitWindow> HitWindow;

	/** A press that came with no Combo Window open, when, and whether a Hit Window was open then or since, for the next Combo Window's InputBuffer. */
	FGameplayTag KeptInput;
	FVector KeptDirection = FVector::ZeroVector;
	double KeptAt = 0.0;
	bool bKeptInHitWindow = false;

	TWeakObjectPtr<AActor> Target;

	/** Where the attack playing turns to without a target. */
	FVector FacingDirection = FVector::ZeroVector;

	/** The Warp Window open, if any, how long it lasts, how long it has left and how far it moved. */
	TWeakObjectPtr<const UKzAnimationNotifyState> Warp;
	float WarpDuration = 0.0f;
	float WarpTimeLeft = 0.0f;
	float WarpMoved = 0.0f;

	/** Per hitbox, where what it hangs from was on the last sweep. */
	TArray<TOptional<FTransform>> PreviousParents;

	/** What the Hit Window has hit, so each target takes one hit. */
	TSet<TWeakObjectPtr<AActor>> HitActors;

	/** Counts the attacks played, so an impact's time stops go to its own attack even once a hit has chained the next. */
	int32 AttackPlays = 0;

	/** The time stops the attack TimeStopsPlay counts has set off, for those off Repeat In Attack. */
	int32 TimeStopsPlay = INDEX_NONE;
	TSet<const UKzTimeStop*> FiredTimeStops;
};