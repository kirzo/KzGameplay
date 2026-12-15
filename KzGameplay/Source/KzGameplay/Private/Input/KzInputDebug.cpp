// Copyright 2026 kirzo

#include "Input/KzInputDebug.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "CoreGlobals.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "UObject/ObjectKey.h"

// Named, not anonymous: unity builds put it beside files with locals of the same names
namespace KzInputDebug
{
	bool bInjected = false;
	bool bAnalog = false;

	constexpr int32 MaxEvents = 24;

	/** Past this many pawns logged, those gone are forgotten. */
	constexpr int32 MaxAvatars = 64;

	TMap<TObjectKey<AActor>, TArray<FKzInputDebugEvent>> Logs;

	/** An analog start nothing ignored or used: the table already shows its value. */
	bool IsUnused(const FKzInputDebugEvent& Entry)
	{
		return Entry.bAnalog && Entry.Kind == EKzInputDebugKind::Press && Entry.Outcome == EKzInputDebugOutcome::None;
	}

	double GetNow(const AActor& Avatar)
	{
		const UWorld* World = Avatar.GetWorld();
		return World ? World->GetRealTimeSeconds() : 0.0;
	}

	FKzInputDebugEvent* Add(const AActor* Avatar, EKzInputDebugKind Kind, FGameplayTag InputTag)
	{
		if (!Avatar)
		{
			return nullptr;
		}

		if (Logs.Num() > MaxAvatars)
		{
			for (auto It = Logs.CreateIterator(); It; ++It)
			{
				if (!It.Key().ResolveObjectPtr())
				{
					It.RemoveCurrent();
				}
			}
		}

		TArray<FKzInputDebugEvent>& Log = Logs.FindOrAdd(Avatar);
		if (!Log.IsEmpty() && IsUnused(Log.Last()))
		{
			Log.Pop();
		}
		if (Log.Num() >= MaxEvents)
		{
			Log.RemoveAt(0);
		}

		FKzInputDebugEvent& Entry = Log.AddDefaulted_GetRef();
		Entry.Time = GetNow(*Avatar);
		Entry.Frame = GFrameCounter;
		Entry.Kind = Kind;
		Entry.InputTag = InputTag;
		Entry.bInjected = bInjected;
		Entry.bAnalog = bAnalog;
		return &Entry;
	}

	FKzInputDebugEvent* FindLast(const AActor* Avatar, TFunctionRef<bool(const FKzInputDebugEvent&)> Predicate)
	{
		if (TArray<FKzInputDebugEvent>* Log = Avatar ? Logs.Find(Avatar) : nullptr)
		{
			for (int32 Index = Log->Num() - 1; Index >= 0; --Index)
			{
				if (Predicate((*Log)[Index]))
				{
					return &(*Log)[Index];
				}
			}
		}
		return nullptr;
	}

	void RecordInput(const AActor* Avatar, EKzInputDebugKind Kind, FGameplayTag InputTag, bool bIgnored, FName IgnoredBy)
	{
		if (FKzInputDebugEvent* Entry = Add(Avatar, Kind, InputTag); Entry && bIgnored)
		{
			Entry->Outcome = EKzInputDebugOutcome::Ignored;
			Entry->Detail = IgnoredBy.ToString();
		}
	}
}

void KzInputDebug::RecordPress(const AActor* Avatar, FGameplayTag InputTag, bool bIgnored, FName IgnoredBy)
{
	RecordInput(Avatar, EKzInputDebugKind::Press, InputTag, bIgnored, IgnoredBy);
}

void KzInputDebug::RecordRelease(const AActor* Avatar, FGameplayTag InputTag, bool bIgnored, FName IgnoredBy)
{
	if (!bAnalog || bIgnored)
	{
		RecordInput(Avatar, EKzInputDebugKind::Release, InputTag, bIgnored, IgnoredBy);
	}
}

void KzInputDebug::RecordOutcome(const AActor* Avatar, FGameplayTag InputTag, EKzInputDebugOutcome Outcome, const FString& Detail)
{
	FKzInputDebugEvent* Entry = FindLast(Avatar, [InputTag](const FKzInputDebugEvent& Candidate)
		{
			return Candidate.Kind == EKzInputDebugKind::Press && Candidate.InputTag == InputTag;
		});

	if (Entry && Entry->Frame == GFrameCounter && Entry->Outcome == EKzInputDebugOutcome::None)
	{
		Entry->Outcome = Outcome;
		Entry->Detail = Detail;
	}
}

void KzInputDebug::RecordReplay(const AActor* Avatar, bool bReplayed)
{
	if (FKzInputDebugEvent* Entry = FindLast(Avatar, [](const FKzInputDebugEvent& Candidate) { return Candidate.Outcome == EKzInputDebugOutcome::Kept; }))
	{
		Entry->Outcome = bReplayed ? EKzInputDebugOutcome::Replayed : EKzInputDebugOutcome::Dropped;
		Entry->ResolvedAt = GetNow(*Avatar);
	}
}

void KzInputDebug::RecordIgnore(const AActor* Avatar, FGameplayTag InputTag, FName SourceID, bool bIgnore, int32 Priority)
{
	if (FKzInputDebugEvent* Entry = Add(Avatar, EKzInputDebugKind::Ignore, InputTag))
	{
		Entry->Detail = SourceID.ToString();
		Entry->bIgnore = bIgnore;
		Entry->Priority = Priority;
	}
}

void KzInputDebug::RecordUnignore(const AActor* Avatar, FGameplayTag InputTag, FName SourceID)
{
	if (FKzInputDebugEvent* Entry = Add(Avatar, EKzInputDebugKind::Unignore, InputTag))
	{
		Entry->Detail = SourceID.ToString();
	}
}

void KzInputDebug::RecordProfile(const AActor* Avatar, const UObject* Profile, EKzInputDebugKind Kind)
{
	if (FKzInputDebugEvent* Entry = Add(Avatar, Kind, FGameplayTag()))
	{
		Entry->Detail = GetNameSafe(Profile);
	}
}

TConstArrayView<FKzInputDebugEvent> KzInputDebug::GetEvents(const AActor* Avatar)
{
	const TArray<FKzInputDebugEvent>* Log = Avatar ? Logs.Find(Avatar) : nullptr;
	if (!Log)
	{
		return {};
	}

	const TConstArrayView<FKzInputDebugEvent> Events(*Log);
	return !Events.IsEmpty() && IsUnused(Events.Last()) ? Events.LeftChop(1) : Events;
}

FString KzInputDebug::GetDebugName(const UObject* Object)
{
	if (!Object)
	{
		return TEXT("none");
	}

	FString Name = Object->GetClass()->GetName();
	Name.RemoveFromEnd(TEXT("_C"));
	return Name;
}
#endif