// Copyright 2026 kirzo

#include "Combat/KzTimeStop.h"
#include "Combat/KzTimeDilationSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

void UKzTimeStop::Apply(AActor* Instigator, TConstArrayView<AActor*> Receivers, float InDuration) const
{
	const AActor* WorldContext = Instigator ? Instigator : Receivers.IsEmpty() ? nullptr : Receivers[0];
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UKzTimeDilationSubsystem* Subsystem = World ? World->GetSubsystem<UKzTimeDilationSubsystem>() : nullptr;
	if (!Subsystem || InDuration <= 0.0f)
	{
		return;
	}

	if (bAffectsEveryoneElse)
	{
		TArray<AActor*, TInlineAllocator<4>> Spared;
		if (!bAffectsInstigator)
		{
			Spared.Add(Instigator);
		}
		if (!bAffectsReceivers)
		{
			Spared.Append(Receivers.GetData(), Receivers.Num());
		}
		Subsystem->HoldWorld(*this, InDuration, Spared);
		return;
	}

	if (bAffectsInstigator)
	{
		Subsystem->Hold(Instigator, *this, InDuration);
	}
	if (bAffectsReceivers)
	{
		for (AActor* Receiver : Receivers)
		{
			Subsystem->Hold(Receiver, *this, InDuration);
		}
	}
}

void UKzTimeStop::PostLoad()
{
	Super::PostLoad();

	// Saved as a Hit Stop with one side only; both sides, its default, was never saved and is how Affects starts
	if (Scope_DEPRECATED != EKzHitStopScope::Unset)
	{
		bAffectsInstigator = Scope_DEPRECATED != EKzHitStopScope::Receiver;
		bAffectsReceivers = Scope_DEPRECATED != EKzHitStopScope::Instigator;
		Scope_DEPRECATED = EKzHitStopScope::Unset;
	}
}

UKzSlowMotion::UKzSlowMotion()
{
	Duration = 0.5f;
	bRepeatInAttack = false;
	bAffectsEveryoneElse = true;
}

void FKzTimeStops::PostSerialize(const FArchive& Ar)
{
	// Saved with a Hit Stop and a Slow Motion side by side: the one it had, the Hit Stop if both
	if (!Ar.IsLoading() || TimeStop || (!HitStop_DEPRECATED && !SlowMotion_DEPRECATED))
	{
		return;
	}

	const bool bHitStop = HitStop_DEPRECATED != nullptr;
	TimeStop = bHitStop ? HitStop_DEPRECATED : SlowMotion_DEPRECATED;
	bOverrideDuration = bHitStop ? bOverrideHitStopDuration_DEPRECATED : bOverrideSlowMotionDuration_DEPRECATED;
	Duration = bHitStop ? HitStopDuration_DEPRECATED : SlowMotionDuration_DEPRECATED;
	HitStop_DEPRECATED = nullptr;
	SlowMotion_DEPRECATED = nullptr;
}