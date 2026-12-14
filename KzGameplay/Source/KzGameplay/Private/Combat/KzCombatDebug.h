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

	/** The target's guard before and after, when it has one that wears. */
	bool bGuard = false;
	float GuardBefore = 0.0f;
	float GuardAfter = 0.0f;

	/** How the parry went: the frame of the window it fell in, or how early or late the window was. */
	FString Timing;

	/** Not parried, with no window just before it: one opening soon after tells how late it was. */
	bool bAwaitingWindow = false;
};

/**
 * What the combat debug shows, kz.Combat.Draw in the world and the KzCombat gameplay debugger category: the last hits resolved, and the parry windows
 * of whoever defends.
 */
namespace KzCombatDebug
{
	/** Whether to draw in the world: kz.Combat.Draw is on, or the KzCombat category is showing. */
	bool IsDrawing();
	void MarkCategoryShown();

	void RecordHit(AActor* Attacker, const FKzComboHit& Hit, const FString& Attack, const FKzGuardInfo& GuardBefore);
	void ParryOpened(AActor& Defender, bool bOnRelease, float Seconds);
	void ParryClosed(const AActor& Defender);

	/** The hits kept, oldest first. */
	TConstArrayView<FKzCombatDebugHit> GetHits();

	/** Defender's parry window, if open: the frame it is in, and how many it has. */
	bool GetOpenWindow(const AActor& Defender, int32& OutFrame, int32& OutFrames);

	/** Whether Defender's parry windows open as it lets go of its guard; false if it never opened one. */
	bool GetParryOn(const AActor& Defender, bool& bOutOnRelease);

	const TCHAR* GetResultName(EKzHitResult Result);
	FColor GetResultColor(EKzHitResult Result);
	const TCHAR* GetResultTag(EKzHitResult Result);

	const TCHAR* GetPhaseName(EKzAttackDebugPhase Phase);
	FColor GetPhaseColor(EKzAttackDebugPhase Phase);
	const TCHAR* GetPhaseTag(EKzAttackDebugPhase Phase);

	/** An attack going on: an arrow to its target, what it is and how far along over its user, and over the target, how it defends. */
	void DrawAttack(const UKzComboInstance& Instance);
}
#endif