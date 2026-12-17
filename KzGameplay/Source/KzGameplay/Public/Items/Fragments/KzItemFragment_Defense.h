// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Animation/KzAnimationNotifyState.h"
#include "Combat/KzCombatTypes.h"
#include "Combat/KzTimeStop.h"
#include "GameplayTagContainer.h"
#include "Items/KzItemFragment.h"
#include "UObject/SoftObjectPtr.h"
#include "KzItemFragment_Defense.generated.h"

class UKzDefenseGraph;

/** How a worn guard comes back. */
UENUM(BlueprintType)
enum class EKzGuardRecovery : uint8
{
	/** Whole again each time the guard is raised. */
	OnRaise,

	/** Bit by bit while the guard is down, after a delay. */
	OverTime
};

/**
 * An item its holder defends with, such as a shield: without one equipped, State.Blocking and State.Parrying stop nothing.
 * While equipped it gives Equipment.Defense.Block and Equipment.Defense.Parry, for the abilities that need them.
 */
UCLASS(ClassGroup = "Weapons", DisplayName = "Defense")
class KZGAMEPLAY_API UKzItemFragment_Defense : public UKzItemFragment
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Defense")
	TSoftObjectPtr<UKzDefenseGraph> Graph;

	/** How wide in front of its holder it blocks; zero does not block. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (ClampMin = "0", ClampMax = "360", Units = "Degrees"))
	float BlockAngle = 120.0f;

	/**
	 * How much the guard takes, by the Guard Damage of the hits it blocks, before it breaks: 3 against hits of 1 breaks on the third. Zero never wears
	 * out; only Guard Break attacks break it. Kept by the Block ability, so a block from anywhere else never wears out either.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (ClampMin = "0"))
	float Guard = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (EditCondition = "Guard > 0", EditConditionHides))
	EKzGuardRecovery GuardRecovery = EKzGuardRecovery::OnRaise;

	/** How much of the guard comes back each second it is down. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (ClampMin = "0", EditCondition = "Guard > 0 && GuardRecovery == EKzGuardRecovery::OverTime", EditConditionHides))
	float RecoveryRate = 1.0f;

	/** How long after the guard is lowered it starts coming back. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (ClampMin = "0", Units = "Seconds", EditCondition = "Guard > 0 && GuardRecovery == EKzGuardRecovery::OverTime", EditConditionHides))
	float RecoveryDelay = 1.0f;

	/** Comes back a whole point at a time, one every 1 / Recovery Rate seconds, rather than bit by bit: half a point back never stops half a hit. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (EditCondition = "Guard > 0 && GuardRecovery == EKzGuardRecovery::OverTime", EditConditionHides))
	bool bWholeUnits = false;

	/** How long after the guard breaks it can't be raised again, with State.GuardBroken; then it is whole again. Kept by the Block ability. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (ClampMin = "0", Units = "Seconds"))
	float BrokenTime = 2.0f;

	/**
	 * Material parameter the item's meshes get the guard's wear in while equipped, on every machine: 0 whole, 1 broken, rising with each blocked hit
	 * and falling as it comes back. A blade that glows hotter, a shield that cracks. None sets nothing.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (EditCondition = "Guard > 0", EditConditionHides))
	FName WearParameter;

	/** Executed on the holder when it blocks, where the blow lands: sparks, a clang. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (Categories = "GameplayCue"))
	FGameplayTag BlockCue;

	/** Executed when the block breaks; none uses the Block Cue. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (Categories = "GameplayCue"))
	FGameplayTag GuardBreakCue;

	/** Executed at the item when Broken Time is over and the guard is whole again. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (Categories = "GameplayCue", EditCondition = "BrokenTime > 0", EditConditionHides))
	FGameplayTag GuardRestoredCue;

	/**
	 * What an attacker gets when this item blocks it, such as Reaction.Blocked to bounce off a shield, in place of the project's in Kz Combat.
	 * A Hit Window with its own Blocked Reaction keeps it. None leaves it to the project.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block", meta = (Categories = "Reaction"))
	FGameplayTag BlockedReaction;

	/** The instant it blocks, the attacker being the Instigator and the holder the Receiver. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Block")
	FKzTimeStops OnBlock;

	/** How wide in front of its holder it parries; zero does not parry. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry", meta = (ClampMin = "0", ClampMax = "360", Units = "Degrees"))
	float ParryAngle = 0.0f;

	/** How long a hit within Parry Angle is parried, from when the Block ability's Parry On says: letting the guard go, or raising it. Zero never parries. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry", meta = (EditCondition = "ParryAngle > 0", EditConditionHides))
	FKzAnimTime ParryWindow = FKzAnimTime(6.0f, EKzAnimTimeUnit::Frames);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry", meta = (Categories = "GameplayCue"))
	FGameplayTag ParryCue;

	/** The instant it parries, the holder being the Instigator and all it parries, the Block ability's Parry Radius included, the Receivers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Parry")
	FKzTimeStops OnParry;

	virtual void GetRequiredFragments(TArray<TSubclassOf<UKzItemFragment>>& OutRequired) const override;
	virtual void GetEquippedTags(FGameplayTagContainer& OutTags) const override;
	virtual void GetPreloadPaths(TArray<FSoftObjectPath>& OutPaths) const override;
	virtual void PostLoad() override;

private:
	UPROPERTY()
	TObjectPtr<const UKzTimeStop> BlockHitStop_DEPRECATED;
};