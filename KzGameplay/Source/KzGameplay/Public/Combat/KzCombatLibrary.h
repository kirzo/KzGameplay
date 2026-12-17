// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Combat/KzCombatTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Templates/SubclassOf.h"
#include "KzCombatLibrary.generated.h"

class UGameplayEffect;

UCLASS()
class KZGAMEPLAY_API UKzCombatLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * How Target takes a hit from Attacker: ignored if Attacker's faction sees it as friendly, unless Kz Combat allows friendly fire; then as the
	 * defense graphs say, the project's in Kz Combat and its items', with the Defend node that stops it in OutDefense. Targets without an ability
	 * system are always hit.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static EKzHitResult ResolveHit(const AActor* Attacker, const AActor* Target, const FGameplayTagContainer& AttackTags, float GuardDamage, FKzHitDefense& OutDefense);

	/**
	 * Applies a combo hit as the combo ability does: on a hit, the damage effect with BaseDamage times the hit's multiplier as Data.Damage, the
	 * attack's effects, the target's reaction and the attack's cues; on a defended one, what its Defend node says, but a time stop on the defender,
	 * which the combo sets off with its own.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	static void ApplyComboHit(AActor* Attacker, const FKzComboHit& Hit, TSubclassOf<UGameplayEffect> DamageEffect, float BaseDamage, const UObject* SourceObject);

	/** How worn Holder's guard is now, from 0, whole, to 1, broken: 1 minus Guard over MaxGuard; 0 without MaxGuard. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static float GetGuardWear(const AActor* Holder);

	/**
	 * How Holder's guard stands now, for a HUD: MaxGuard's points, Guard left, State.Blocking, and State.GuardBroken with how far along the effect that
	 * gives it is. Next is how far along the period of the effect that brings Guard back is, where its timer runs: the server. Empty without MaxGuard.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static FKzGuardInfo GetGuard(const AActor* Holder);

	/** The side something at From is on, seen from Actor: Direction.Front, Back, Left or Right. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static FGameplayTag GetDirectionTag(const AActor* Actor, const FVector& From);

	/** Whether From lies within Angle degrees in front of Actor, on the ground plane. */
	static bool IsInFront(const AActor& Actor, const FVector& From, float Angle);

	/** Moves Actor by Delta through its movement component when it has one, sliding along what blocks it, as attacks close in or step forward. */
	static void MoveBy(AActor& Actor, const FVector& Delta);
};