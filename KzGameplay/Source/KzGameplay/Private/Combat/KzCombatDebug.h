// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "Combat/KzCombatTypes.h"
#include "Combat/KzComboInstance.h"

/** A hit as the combat debug keeps it. */
struct FKzCombatDebugHit
{
	double Time = 0.0;
	TWeakObjectPtr<AActor> Attacker;
	TWeakObjectPtr<AActor> Target;
	FString Attack;
	EKzHitResult Result = EKzHitResult::Hit;

	/** HIT, IGNORED, or the leaf of the Defense that stopped it, in its Defend node's color. */
	FString ResultName;
	FColor ResultColor = FColor::Red;

	/** The target's guard before and after, when it has one that wears. */
	bool bGuard = false;
	float GuardBefore = 0.0f;
	float GuardAfter = 0.0f;

	/** How it fell against a Tag Time node it went through: the frame of the window it fell in, or how early or late the tag came. */
	FString Timing;

	/** Without the tag a Tag Time node read: gaining it soon after tells how late it came. */
	FGameplayTag AwaitedTag;
};

/**
 * What the combat debug shows, kz.Combat.Draw in the world and the KzCombat gameplay debugger category: the last hits resolved, and the Tag Time
 * windows of whoever defends.
 */
namespace KzCombatDebug
{
	/** Whether to draw in the world: kz.Combat.Draw is on, or the KzCombat category is showing. */
	bool IsDrawing();
	void MarkCategoryShown();

	void RecordHit(AActor* Attacker, const FKzComboHit& Hit, const FString& Attack, const FKzGuardInfo& GuardBefore);

	/** A Tag Time node read how long Defender has had Tag, for the hit being resolved. */
	void TagTimeChecked(const AActor& Defender, FGameplayTag Tag, TOptional<double> Age, double Limit);

	/** Avatar gained Tag: how late it came for the hits that awaited it. */
	void TagGained(AActor& Avatar, FGameplayTag Tag);

	/** The hits kept, oldest first. */
	TConstArrayView<FKzCombatDebugHit> GetHits();

	/** Defender's open Tag Time window, by its graphs' nodes that read it: its tag, the frame it is in, and how many it has. */
	bool GetOpenWindow(const AActor& Defender, FGameplayTag& OutTag, int32& OutFrame, int32& OutFrames);

	/** The canvas tag of the named color nearest to Color, such as {cyan}. */
	FString GetColorTag(const FColor& Color);

	const TCHAR* GetPhaseName(EKzAttackDebugPhase Phase);
	FColor GetPhaseColor(EKzAttackDebugPhase Phase);
	const TCHAR* GetPhaseTag(EKzAttackDebugPhase Phase);

	/** An attack going on: an arrow to its target, what it is and how far along over its user, and over the target, how it defends. */
	void DrawAttack(const UKzComboInstance& Instance);
}
#endif