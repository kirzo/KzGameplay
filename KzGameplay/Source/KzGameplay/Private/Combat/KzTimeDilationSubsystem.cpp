// Copyright 2026 kirzo

#include "Combat/KzTimeDilationSubsystem.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/KzTimeStop.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"

namespace
{
	// A frozen actor still ticks this slowly, a millisecond each second: a zero delta breaks what divides by it, such as an AnimBlueprint's turn rate.
	constexpr float MinDilation = 0.001f;
}

float UKzTimeDilationSubsystem::Evaluate(const FRichCurve& Curve, float Time, const FFloatInterval& Range)
{
	const float Low = FMath::Min(Range.Min, Range.Max);
	const float High = FMath::Max(Range.Min, Range.Max);
	const float Alpha = Curve.IsEmpty() ? 0.0f : Curve.Eval(Time);
	return FMath::Clamp(FMath::Lerp(Range.Min, Range.Max, Alpha), Low, High);
}

float UKzTimeDilationSubsystem::FRequest::GetDilation() const
{
	if (DelayLeft > 0.0f)
	{
		return 1.0f;
	}
	const float Time = Duration > 0.0f ? FMath::Clamp(1.0f - TimeLeft / Duration, 0.0f, 1.0f) : 0.0f;
	return FMath::Clamp(Evaluate(Curve, Time, Range), MinDilation, 1.0f);
}

bool UKzTimeDilationSubsystem::FRequest::Advance(float Delta)
{
	if (DelayLeft > 0.0f)
	{
		DelayLeft -= Delta;
		return true;
	}
	TimeLeft -= Delta;
	return TimeLeft > 0.0f;
}

bool UKzTimeDilationSubsystem::FRequest::Spares(const AActor* Actor) const
{
	return Spared.ContainsByPredicate([Actor](const TWeakObjectPtr<AActor>& Weak) { return Weak.Get() == Actor; });
}

bool UKzTimeDilationSubsystem::FRequest::Leaves(const FGameplayTag& Tag) const
{
	return Tag.IsValid() && Tag.MatchesAny(Except);
}

bool UKzTimeDilationSubsystem::FRequest::IsCanceledBy(const FGameplayTagContainer& AbilityTags) const
{
	// Matched as abilities block one another: the ability's tags, parents included, against those listed
	return !CancelableBy.IsEmpty() && AbilityTags.HasAny(CancelableBy);
}

UKzTimeDilationSubsystem::FRequest UKzTimeDilationSubsystem::MakeRequest(const UKzTimeStop& Stop, float Duration)
{
	FRequest Request;
	Request.Range = Stop.TimeDilation;
	if (const FRichCurve* Curve = Stop.Curve.GetRichCurveConst())
	{
		Request.Curve = *Curve;
	}
	Request.Duration = Duration;
	Request.TimeLeft = Duration;
	Request.DelayLeft = Stop.Delay;
	Request.CancelableBy = Stop.CancelableBy;
	Request.Except = Stop.Except;
	return Request;
}

void UKzTimeDilationSubsystem::AdvanceRequests(TArray<FRequest>& Requests, float Delta)
{
	for (int32 Index = Requests.Num() - 1; Index >= 0; --Index)
	{
		if (!Requests[Index].Advance(Delta))
		{
			Requests.RemoveAtSwap(Index);
		}
	}
}

float UKzTimeDilationSubsystem::GetSlowest(const TArray<FRequest>& Requests, const AActor* Actor, const FGameplayTag& Tag)
{
	float Slowest = 1.0f;
	for (const FRequest& Request : Requests)
	{
		if ((!Actor || !Request.Spares(Actor)) && !Request.Leaves(Tag))
		{
			Slowest = FMath::Min(Slowest, Request.GetDilation());
		}
	}
	return Slowest;
}

void UKzTimeDilationSubsystem::ShiftEffects(AActor& Actor, float Factor, float Delta)
{
	// Durations run on the world's timers: moving their start by what the actor lost or gained against the world makes them count its time
	const float Shift = Delta * (1.0f - Factor);
	UAbilitySystemComponent* AbilitySystem = Actor.HasAuthority() ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(&Actor) : nullptr;
	if (!AbilitySystem || FMath::IsNearlyZero(Shift))
	{
		return;
	}

	// Gathered first: an effect that runs out on the shift is removed, and what that sets off may change the list
	TArray<FActiveGameplayEffectHandle, TInlineAllocator<8>> Timed;
	for (auto It = AbilitySystem->GetActiveGameplayEffects().CreateConstIterator(); It; ++It)
	{
		if (It->GetDuration() > 0.0f && !It->IsPendingRemove)
		{
			Timed.Add(It->Handle);
		}
	}
	for (const FActiveGameplayEffectHandle& Handle : Timed)
	{
		AbilitySystem->ModifyActiveEffectStartTime(Handle, Shift);
	}
}

void UKzTimeDilationSubsystem::Dilate(AActor* Actor, float Dilation, float Duration)
{
	if (Dilation >= 1.0f)
	{
		return;
	}

	FRequest Request;
	Request.Range = FFloatInterval(Dilation, Dilation);
	Request.Duration = Duration;
	Request.TimeLeft = Duration;
	AddRequest(Actor, MoveTemp(Request));
}

void UKzTimeDilationSubsystem::Hold(AActor* Actor, const UKzTimeStop& Stop, float Duration)
{
	AddRequest(Actor, MakeRequest(Stop, Duration));
}

void UKzTimeDilationSubsystem::HoldWorld(const UKzTimeStop& Stop, float Duration, TConstArrayView<AActor*> Spared)
{
	if (Duration <= 0.0f)
	{
		return;
	}

	FRequest Request = MakeRequest(Stop, Duration);
	for (AActor* Actor : Spared)
	{
		if (Actor)
		{
			Request.Spared.Add(Actor);
			Track(*Actor);
		}
	}
	WorldRequests.Add(MoveTemp(Request));
	Refresh();
}

void UKzTimeDilationSubsystem::SetWorldDilation(const UObject* Source, const UObject* Owner, float Dilation)
{
	WorldDilations.Add(TPair<FObjectKey, FObjectKey>(Source, Owner), FMath::Clamp(Dilation, MinDilation, 1.0f));
	Refresh();
}

void UKzTimeDilationSubsystem::ClearWorldDilation(const UObject* Source, const UObject* Owner)
{
	if (WorldDilations.Remove(TPair<FObjectKey, FObjectKey>(Source, Owner)) > 0)
	{
		Refresh();
	}
}

void UKzTimeDilationSubsystem::Cancel(AActor* Actor, const FGameplayTagContainer& AbilityTags)
{
	if (!Actor || AbilityTags.IsEmpty())
	{
		return;
	}

	bool bChanged = false;
	if (FDilated* Dilated = Actors.Find(Actor))
	{
		bChanged = Dilated->Requests.RemoveAllSwap([&AbilityTags](const FRequest& Request) { return Request.IsCanceledBy(AbilityTags); }) > 0;
	}
	for (FRequest& Request : WorldRequests)
	{
		if (Request.IsCanceledBy(AbilityTags) && !Request.Spares(Actor))
		{
			Request.Spared.Add(Actor);
			Track(*Actor);
			bChanged = true;
		}
	}

	if (bChanged)
	{
		Refresh();
	}
}

UKzTimeDilationSubsystem::FDilated& UKzTimeDilationSubsystem::Track(AActor& Actor)
{
	if (FDilated* Dilated = Actors.Find(&Actor))
	{
		return *Dilated;
	}

	FDilated New;
	New.BaseDilation = Actor.CustomTimeDilation;
	return Actors.Add(&Actor, MoveTemp(New));
}

void UKzTimeDilationSubsystem::AddRequest(AActor* Actor, FRequest&& Request)
{
	if (Actor && Request.Duration > 0.0f)
	{
		Track(*Actor).Requests.Add(MoveTemp(Request));
		Refresh();
	}
}

float UKzTimeDilationSubsystem::GetDilation(const AActor* Actor, const FGameplayTag& Tag) const
{
	const AWorldSettings* WorldSettings = GetWorld() ? GetWorld()->GetWorldSettings(false, false) : nullptr;
	const float World = WorldSettings ? WorldSettings->GetEffectiveTimeDilation() : 1.0f;
	const FDilated* Dilated = Actor ? Actors.Find(const_cast<AActor*>(Actor)) : nullptr;
	const float Held = Dilated ? GetSlowest(Dilated->Requests, nullptr, Tag) : 1.0f;
	return World / GetWorldDilation() * GetWorldDilation(Actor, Tag) * Held;
}

float UKzTimeDilationSubsystem::GetWorldDilation(const AActor* Actor, const FGameplayTag& Tag) const
{
	float Slowest = GetSlowest(WorldRequests, Actor, Tag);
	for (const TPair<TPair<FObjectKey, FObjectKey>, float>& Pair : WorldDilations)
	{
		Slowest = FMath::Min(Slowest, Pair.Value);
	}
	return Slowest;
}

void UKzTimeDilationSubsystem::Refresh()
{
	const float WorldDilation = GetWorldDilation();
	if (AWorldSettings* WorldSettings = GetWorld() ? GetWorld()->GetWorldSettings(false, false) : nullptr)
	{
		if (WorldRequests.IsEmpty() && WorldDilations.IsEmpty())
		{
			if (BaseWorldDilation.IsSet())
			{
				WorldSettings->SetTimeDilation(BaseWorldDilation.GetValue());
				BaseWorldDilation.Reset();
			}
		}
		else
		{
			if (!BaseWorldDilation.IsSet())
			{
				BaseWorldDilation = WorldSettings->TimeDilation;
			}
			WorldSettings->SetTimeDilation(BaseWorldDilation.GetValue() * WorldDilation);
		}
	}

	for (auto It = Actors.CreateIterator(); It; ++It)
	{
		AActor* Actor = It.Key().Get();
		if (!Actor)
		{
			It.RemoveCurrent();
			continue;
		}

		// Spared: the world's requests that leave it out stop counting for it
		FDilated& Dilated = It.Value();
		Dilated.Factor = GetSlowest(Dilated.Requests) * GetWorldDilation(Actor) / WorldDilation;
		Actor->CustomTimeDilation = Dilated.BaseDilation * Dilated.Factor;

		if (Dilated.Requests.IsEmpty() && !WorldRequests.ContainsByPredicate([Actor](const FRequest& Request) { return Request.Spares(Actor); }))
		{
			Actor->CustomTimeDilation = Dilated.BaseDilation;
			It.RemoveCurrent();
		}
	}
}

void UKzTimeDilationSubsystem::Tick(float DeltaTime)
{
	if (Actors.IsEmpty() && WorldRequests.IsEmpty())
	{
		return;
	}

	// The effects first, at the speed each actor ran this frame, apart from the map: what a removed effect sets off may hold or cancel
	TArray<TPair<TWeakObjectPtr<AActor>, float>, TInlineAllocator<8>> Shifts;
	for (const TPair<TWeakObjectPtr<AActor>, FDilated>& Pair : Actors)
	{
		Shifts.Emplace(Pair.Key, Pair.Value.Factor);
	}
	for (const TPair<TWeakObjectPtr<AActor>, float>& Shift : Shifts)
	{
		if (AActor* Actor = Shift.Key.Get())
		{
			ShiftEffects(*Actor, Shift.Value, DeltaTime);
		}
	}

	for (TPair<TWeakObjectPtr<AActor>, FDilated>& Pair : Actors)
	{
		AdvanceRequests(Pair.Value.Requests, DeltaTime);
	}

	// Real time: dividing DeltaTime by the dilation breaks on a frame that changes it, such as the one a slow motion starts in
	AdvanceRequests(WorldRequests, GetWorld()->GetTime().GetDeltaRealTimeSeconds());

	Refresh();
}

TStatId UKzTimeDilationSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKzTimeDilationSubsystem, STATGROUP_Tickables);
}

void UKzTimeDilationSubsystem::Deinitialize()
{
	for (const TPair<TWeakObjectPtr<AActor>, FDilated>& Pair : Actors)
	{
		if (AActor* Actor = Pair.Key.Get())
		{
			Actor->CustomTimeDilation = Pair.Value.BaseDilation;
		}
	}
	Actors.Reset();

	WorldRequests.Reset();
	WorldDilations.Reset();
	Refresh();
	Super::Deinitialize();
}