// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Abilities/KzEffectApplication.h"
#include "Combat/KzCombatTags.h"
#include "Engine/HitResult.h"
#include "GameplayTagContainer.h"
#include "KzCombatTypes.generated.h"

class UKzDefenseGraph;
class UKzItemDefinition;
class USceneComponent;
struct FKzDefenseNode_Defend;

/** How a target takes a hit, by the defense graphs. KzHitOutcome in Python, where KzLib's FKzHitResult is KzHitResult. */
UENUM(BlueprintType, meta = (ScriptName = "KzHitOutcome"))
enum class EKzHitResult : uint8
{
	/** It does not count, as if it had missed: a friend's, or one a Defend node that doesn't count stops, such as against invulnerability. */
	Ignored,

	/** A Defend node stopped it, which its Defense names. */
	Defended,

	Hit
};

/** Where a blow's direction comes from. */
UENUM(BlueprintType)
enum class EKzHitDirectionMode : uint8
{
	/** One of the project's Hit Directions, by tag, in Project Settings -> Plugins -> Kz Combat. */
	Preset,

	/** Along the hitbox's own motion as it hits, for hitboxes that follow the weapon. Straight through the target if it barely moves. */
	HitboxMotion UMETA(DisplayName = "Hitbox Motion"),

	/** Its own vector. */
	Custom,

	/** Out of the attacker's path: straight to the side of where it faces that the target is on, such as for a charge. */
	Aside
};

/** Only to load hit directions saved before the presets moved to Project Settings, as the preset each had then. */
UENUM()
enum class EKzHitDirectionPreset : uint8
{
	Thrust,
	RightToLeft,
	LeftToRight,
	Overhead,
	Uppercut,
	HitboxMotion,
	Custom,
	None
};

/** Which way a blow travels, which the target's reaction follows: the side it staggers from, how it turns, and where it is pushed. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzHitDirection
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit Direction")
	EKzHitDirectionMode Mode = EKzHitDirectionMode::Preset;

	/** The project's Hit Direction it plays with Mode Preset. One missing there plays straight through the target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit Direction", meta = (Categories = "HitDirection"))
	FGameplayTag PresetTag = KzTags::Combat::HitDirection_Thrust;

	/**
	 * Custom's own, in the hit's frame: X along the ground from the attacker to the target, Y to the attacker's right of that line, Z up. Only its
	 * direction counts. Picking a preset copies the preset's here, so Custom starts from it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hit Direction")
	FVector Vector = FVector::ForwardVector;

	/** The project's vector for a Hit Direction tag, or null if it has none. */
	static const FVector* FindPreset(const FGameplayTag& Tag);

	/** In the world, normalized, for a blow from Attacker, facing Facing, on Target, whose hitbox moved by Motion as it hit. */
	FVector ToWorld(const FVector& Attacker, const FVector& Facing, const FVector& Target, const FVector& Motion) const;

	/** Along the ground and straight out of Path, to the side Offset, from what comes along it, is on. Zero without a Path along the ground. */
	static FVector GetAside(const FVector& Path, const FVector& Offset);

	void PostSerialize(const FArchive& Ar);

private:
	UPROPERTY()
	EKzHitDirectionPreset Preset_DEPRECATED = EKzHitDirectionPreset::None;
};

template<>
struct TStructOpsTypeTraits<FKzHitDirection> : public TStructOpsTypeTraitsBase2<FKzHitDirection>
{
	enum
	{
		WithPostSerialize = true
	};
};

/** What stopped a hit: the Defend node of a defense graph, and the defender's item whose graph it is, if any, and where that is in the world. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzHitDefense
{
	GENERATED_BODY()

	/** The Defend node's name for it, such as Defense.Block. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	FGameplayTag Tag;

	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	TObjectPtr<const UKzDefenseGraph> Graph;

	/** The Defend node, in Graph. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	int32 Node = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	TObjectPtr<const UKzItemDefinition> Item;

	/** The item's actor root or mesh, the defense cue's target component. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	TObjectPtr<USceneComponent> Component;

	/** The Defend node; null if nothing stopped the hit. */
	const FKzDefenseNode_Defend* GetDefend() const;
};

/** How a holder's guard stands, by its Guard and MaxGuard, for a HUD to show. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzGuardInfo
{
	GENERATED_BODY()

	/** MaxGuard rounded up: how many points it has. Zero without a guard. */
	UPROPERTY(BlueprintReadOnly, Category = "Guard")
	int32 Points = 0;

	/** Guard: how much is left, from 0 to MaxGuard. */
	UPROPERTY(BlueprintReadOnly, Category = "Guard")
	float Remaining = 0.0f;

	/** How far the next point is from coming back, from 0 to 1, by the period of the effect that brings Guard back. */
	UPROPERTY(BlueprintReadOnly, Category = "Guard")
	float Next = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Guard")
	bool bRaised = false;

	UPROPERTY(BlueprintReadOnly, Category = "Guard")
	bool bBroken = false;

	/** While broken, how far along the effect that gives State.GuardBroken is, from 0 to 1. */
	UPROPERTY(BlueprintReadOnly, Category = "Guard")
	float BrokenProgress = 0.0f;
};

/** Something an attack hit, once per Hit Window. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzComboHit
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	FHitResult Hit;

	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	EKzHitResult Result = EKzHitResult::Hit;

	/** Times its attacker's Base Damage: the attack's multiplier times its Hit Window's. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	float DamageMultiplier = 1.0f;

	/** What it deals if it lands, as Data.Damage: its attacker's Base Damage as it hits, times its multiplier. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	float Damage = 0.0f;

	/** How much it wears down a guard, as Data.GuardDamage on a defense's effects: its Hit Window's own Guard Damage, or else its damage. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	float GuardDamage = 0.0f;

	/** The reaction the Hit Window asks for; none is Reaction.Hit. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	FGameplayTag Reaction;

	/** Set By Caller ranges for the effect the target's reaction applies: its Hit Window's Reaction Magnitudes. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	TMap<FGameplayTag, FKzFloatRange> ReactionMagnitudes;

	/** What the attacker gets when a defense stops it, by Defense, in place of the Defend node's Attacker Reaction: its Hit Window's. None, nothing. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	TMap<FGameplayTag, FGameplayTag> AttackerReactions;

	/** The attack's and its Hit Window's. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	FGameplayTagContainer AttackTags;

	/** Applied to the target if it lands: the attack's, then its Hit Window's. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	TArray<FKzEffectApplication> Effects;

	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	FGameplayTag ImpactCue;

	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	FGameplayTag AttackerCue;

	/** Which way the blow travels in the world, normalized, by its Hit Window's Direction. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	FVector Direction = FVector::ZeroVector;

	/** How hard it pushes, as a multiplier on the Knockback Window of the target's reaction. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	float Knockback = 1.0f;

	/** Set when a defense stopped it. */
	UPROPERTY(BlueprintReadOnly, Category = "Combo")
	FKzHitDefense Defense;

	/** Whether it reached the target, for the attack's Hit and Miss outputs. */
	bool Counts() const { return Result != EKzHitResult::Ignored; }
};

/** A combo hit as the target data of a reaction event: the hit, which way the blow travels, how hard it pushes, and its reaction's values. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzHitReactionTargetData : public FGameplayAbilityTargetData_SingleTargetHit
{
	GENERATED_BODY()

	/** In the world, normalized. Zero has the blow come straight from the event's instigator. */
	UPROPERTY()
	FVector Direction = FVector::ZeroVector;

	UPROPERTY()
	float Knockback = 1.0f;

	/** Set By Caller values for the effect the reaction applies, already picked from the Hit Window's ranges. */
	UPROPERTY()
	TMap<FGameplayTag, float> Magnitudes;

	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
	bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess);
};

template<>
struct TStructOpsTypeTraits<FKzHitReactionTargetData> : public TStructOpsTypeTraitsBase2<FKzHitReactionTargetData>
{
	enum
	{
		WithNetSerializer = true
	};
};