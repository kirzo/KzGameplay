// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "GameplayTagContainer.h"

class AActor;

enum class EKzInputDebugKind : uint8
{
	Press,
	Release,
	Ignore,
	Unignore,
	ProfilePushed,
	ProfileRemoved,
	ProfileBase
};

/** What came of a press. */
enum class EKzInputDebugOutcome : uint8
{
	None,
	Ignored,
	Activated,
	Heard,
	SentEvent,
	Kept,
	Replayed,
	Dropped
};

/** Something an input handler went through, as the input debug keeps it. */
struct FKzInputDebugEvent
{
	double Time = 0.0;
	uint64 Frame = 0;
	EKzInputDebugKind Kind = EKzInputDebugKind::Press;
	FGameplayTag InputTag;

	/** From PressInput, ReleaseInput or SetInputAxis rather than a device. */
	bool bInjected = false;

	/** An analog input starting or ending. */
	bool bAnalog = false;

	EKzInputDebugOutcome Outcome = EKzInputDebugOutcome::None;

	/** Who: the ability, the ignore's source, the event or the profile. */
	FString Detail;

	/** An ignore's value and priority. */
	bool bIgnore = false;
	int32 Priority = 0;

	/** When a kept press was replayed or let go. */
	double ResolvedAt = 0.0;
};

/**
 * What the KzInput gameplay debugger category shows of the past: each pawn's last presses and releases with what came of them, and the
 * ignores and profiles it got.
 */
namespace KzInputDebug
{
	/** Set while PressInput, ReleaseInput or SetInputAxis run. */
	extern bool bInjected;

	/** Set while an analog input starts or ends: kept only if it was ignored or something used it. */
	extern bool bAnalog;

	void RecordPress(const AActor* Avatar, FGameplayTag InputTag, bool bIgnored, FName IgnoredBy);
	void RecordRelease(const AActor* Avatar, FGameplayTag InputTag, bool bIgnored, FName IgnoredBy);

	/** What came of the press of InputTag recorded this frame, if nothing has yet. */
	void RecordOutcome(const AActor* Avatar, FGameplayTag InputTag, EKzInputDebugOutcome Outcome, const FString& Detail = FString());

	/** The last press kept, replayed by a Cancel Window or let go. */
	void RecordReplay(const AActor* Avatar, bool bReplayed);

	void RecordIgnore(const AActor* Avatar, FGameplayTag InputTag, FName SourceID, bool bIgnore, int32 Priority);
	void RecordUnignore(const AActor* Avatar, FGameplayTag InputTag, FName SourceID);
	void RecordProfile(const AActor* Avatar, const UObject* Profile, EKzInputDebugKind Kind);

	/** Avatar's events, oldest first. */
	TConstArrayView<FKzInputDebugEvent> GetEvents(const AActor* Avatar);

	/** An object's class name, without a Blueprint's _C. */
	FString GetDebugName(const UObject* Object);
}
#endif