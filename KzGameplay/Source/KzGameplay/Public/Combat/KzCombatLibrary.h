// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Combat/KzCombatTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Templates/SubclassOf.h"
#include "KzCombatLibrary.generated.h"

class UGameplayEffect;
class UKzItemFragment_Defense;

UCLASS()
class KZGAMEPLAY_API UKzCombatLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * How Target takes a hit from Attacker: ignored if Attacker's faction sees it as friendly, unless Kz Combat allows friendly fire; then
	 * State.Invulnerable, State.Parrying and State.Blocking in that order, the last two only within the angle of an equipped item with the Defense
	 * fragment, which OutDefense names. A block breaks against Attack.GuardBreak, or when GuardDamage wears through the guard its Block ability keeps.
	 * Other targets without an ability system are always hit.
	 */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static EKzHitResult ResolveHit(const AActor* Attacker, const AActor* Target, const FGameplayTagContainer& AttackTags, float GuardDamage, FKzHitDefense& OutDefense);

	/**
	 * Applies a combo hit as the combo ability does: the damage effect with BaseDamage times the hit's multiplier as Data.Damage, the reaction events
	 * to defender and attacker, the attack's Impact Cue on a hit, the defending item's cues on a block or a parry, and the wear on the defender's guard.
	 * A parry also reaches whoever is within the defender's Block ability's Parry Radius, and sets off the defending item's On Parry time stop.
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	static void ApplyComboHit(AActor* Attacker, const FKzComboHit& Hit, TSubclassOf<UGameplayEffect> DamageEffect, float BaseDamage, const UObject* SourceObject);

	/** Holder's equipped item with the Defense fragment that blocks widest, not put away; null without one. */
	static const UKzItemFragment_Defense* FindHeldDefense(const AActor& Holder);

	/** How worn Holder's guard is now, from 0, whole, to 1, broken, against the Guard of the Defense item it holds; 0 without one. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	static float GetGuardWear(const AActor* Holder);

	/** How Holder's guard stands now, on any machine: its points, what is left, the next one coming back and the break. Empty without one that wears. */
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