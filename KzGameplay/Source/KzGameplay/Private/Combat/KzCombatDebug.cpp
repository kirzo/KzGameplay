// Copyright 2026 kirzo

#include "Combat/KzCombatDebug.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/KzCombatLibrary.h"
#include "Combat/KzCombatTags.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "UObject/ObjectKey.h"

// Named, not anonymous: unity builds put it beside files with locals of the same names
namespace KzCombatDebug
{
	TAutoConsoleVariable<bool> CVarDraw(TEXT("kz.Combat.Draw"), false, TEXT("Draws combat in the world: an arrow from each attacker to its target, yellow winding up, red striking, grey recovering; over the target, whether it blocks or parries; and each hit's result with its parry timing."));

	/** Frames as Parry Window counts them, an FKzAnimTime without an animation. */
	constexpr double FramesPerSecond = 30.0;

	/** How far a parry window can be from a hit to say how early or late it was. */
	constexpr double TimingMargin = 0.5;

	constexpr int32 MaxHits = 32;

	/** Above the top of the capsule: what an attack is doing, how its target defends, a hit's timing and its result. */
	constexpr float AttackHeight = 25.0f;
	constexpr float DefenseHeight = 50.0f;
	constexpr float TimingHeight = 80.0f;
	constexpr float ResultHeight = 105.0f;
	constexpr float ResultTime = 1.0f;

	struct FParryWindow
	{
		bool bOpen = false;
		bool bOnRelease = true;
		double OpenedAt = 0.0;
		double ClosedAt = 0.0;
		float Seconds = 0.0f;
	};

	TArray<FKzCombatDebugHit> Hits;
	TMap<TObjectKey<AActor>, FParryWindow> ParryWindows;
	double CategoryShownAt = -1.0;

	int32 CountFrames(double Seconds)
	{
		return FMath::Max(FMath::CeilToInt(Seconds * FramesPerSecond - UE_KINDA_SMALL_NUMBER), 1);
	}

	const TCHAR* GetVerb(const FParryWindow& Window)
	{
		return Window.bOnRelease ? TEXT("released") : TEXT("raised");
	}

	void DrawLabel(AActor& Actor, float Height, const FString& Text, const FColor& Color, float Duration, float Scale = 1.0f)
	{
		DrawDebugString(Actor.GetWorld(), FVector(0.0, 0.0, Actor.GetSimpleCollisionHalfHeight() + Height), Text, &Actor, Color, Duration, true, Scale);
	}
}

bool KzCombatDebug::IsDrawing()
{
	return CVarDraw.GetValueOnGameThread() || FPlatformTime::Seconds() - CategoryShownAt < 0.25;
}

void KzCombatDebug::MarkCategoryShown()
{
	CategoryShownAt = FPlatformTime::Seconds();
}

void KzCombatDebug::RecordHit(AActor* Attacker, const FKzComboHit& Hit, const FString& Attack, const FKzGuardInfo& GuardBefore)
{
	AActor* Target = Hit.Hit.GetActor();
	const UWorld* World = Target ? Target->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}

	if (Hits.Num() >= MaxHits)
	{
		Hits.RemoveAt(0);
	}
	FKzCombatDebugHit& Entry = Hits.AddDefaulted_GetRef();
	Entry.Time = World->GetTimeSeconds();
	Entry.Attacker = Attacker;
	Entry.Target = Target;
	Entry.Attack = Attack;
	Entry.Result = Hit.Result;
	Entry.bGuard = GuardBefore.Points > 0;
	Entry.GuardBefore = GuardBefore.Remaining;
	Entry.GuardAfter = UKzCombatLibrary::GetGuard(Target).Remaining;

	// The parry closes its window before this, so it is read from when it opened
	if (const FParryWindow* Window = ParryWindows.Find(Target))
	{
		if (Hit.Result == EKzHitResult::Parried)
		{
			const int32 Frames = FMath::Max(FMath::RoundToInt(Window->Seconds * FramesPerSecond), 1);
			const int32 Frame = FMath::Clamp(FMath::FloorToInt((Entry.Time - Window->OpenedAt) * FramesPerSecond) + 1, 1, Frames);
			Entry.Timing = FString::Printf(TEXT("frame %d of %d"), Frame, Frames);
		}
		else if (Window->bOpen)
		{
			Entry.Timing = TEXT("in the window, not parried");
		}
		else if (Entry.Time - Window->ClosedAt <= TimingMargin)
		{
			Entry.Timing = FString::Printf(TEXT("%s %d f early"), GetVerb(*Window), CountFrames(Entry.Time - Window->ClosedAt));
		}
	}
	Entry.bAwaitingWindow = Hit.Result != EKzHitResult::Parried && Entry.Timing.IsEmpty();

	if (IsDrawing())
	{
		DrawLabel(*Target, ResultHeight, GetResultName(Entry.Result), GetResultColor(Entry.Result), ResultTime, 1.5f);
		if (!Entry.Timing.IsEmpty())
		{
			DrawLabel(*Target, TimingHeight, Entry.Timing, GetResultColor(Entry.Result), ResultTime);
		}
	}
}

void KzCombatDebug::ParryOpened(AActor& Defender, bool bOnRelease, float Seconds)
{
	const UWorld* World = Defender.GetWorld();
	if (!World)
	{
		return;
	}

	FParryWindow& Window = ParryWindows.FindOrAdd(&Defender);
	Window.bOpen = true;
	Window.bOnRelease = bOnRelease;
	Window.OpenedAt = World->GetTimeSeconds();
	Window.Seconds = Seconds;

	// The hits it came too late for
	for (FKzCombatDebugHit& Hit : Hits)
	{
		if (Hit.bAwaitingWindow && Hit.Target.Get() == &Defender && Window.OpenedAt - Hit.Time <= TimingMargin)
		{
			Hit.bAwaitingWindow = false;
			Hit.Timing = FString::Printf(TEXT("%s %d f late"), GetVerb(Window), CountFrames(Window.OpenedAt - Hit.Time));
			if (IsDrawing())
			{
				DrawLabel(Defender, TimingHeight, Hit.Timing, GetResultColor(Hit.Result), ResultTime);
			}
		}
	}
}

void KzCombatDebug::ParryClosed(const AActor& Defender)
{
	FParryWindow* Window = ParryWindows.Find(&Defender);
	const UWorld* World = Defender.GetWorld();
	if (Window && World)
	{
		Window->bOpen = false;
		Window->ClosedAt = World->GetTimeSeconds();
	}
}

TConstArrayView<FKzCombatDebugHit> KzCombatDebug::GetHits()
{
	return Hits;
}

bool KzCombatDebug::GetOpenWindow(const AActor& Defender, int32& OutFrame, int32& OutFrames)
{
	const FParryWindow* Window = ParryWindows.Find(&Defender);
	const UWorld* World = Defender.GetWorld();
	if (!Window || !Window->bOpen || !World)
	{
		return false;
	}

	OutFrames = FMath::Max(FMath::RoundToInt(Window->Seconds * FramesPerSecond), 1);
	OutFrame = FMath::Clamp(FMath::FloorToInt((World->GetTimeSeconds() - Window->OpenedAt) * FramesPerSecond) + 1, 1, OutFrames);
	return true;
}

bool KzCombatDebug::GetParryOn(const AActor& Defender, bool& bOutOnRelease)
{
	const FParryWindow* Window = ParryWindows.Find(&Defender);
	bOutOnRelease = Window && Window->bOnRelease;
	return Window != nullptr;
}

const TCHAR* KzCombatDebug::GetResultName(EKzHitResult Result)
{
	switch (Result)
	{
	case EKzHitResult::Parried:		return TEXT("PARRY");
	case EKzHitResult::Blocked:		return TEXT("BLOCK");
	case EKzHitResult::GuardBroken:	return TEXT("GUARD BROKEN");
	case EKzHitResult::Hit:			return TEXT("HIT");
	default:						return TEXT("IGNORED");
	}
}

FColor KzCombatDebug::GetResultColor(EKzHitResult Result)
{
	switch (Result)
	{
	case EKzHitResult::Parried:		return FColor::Green;
	case EKzHitResult::Blocked:		return FColor::Cyan;
	case EKzHitResult::GuardBroken:	return FColor::Orange;
	case EKzHitResult::Hit:			return FColor::Red;
	default:						return FColor::Silver;
	}
}

const TCHAR* KzCombatDebug::GetResultTag(EKzHitResult Result)
{
	switch (Result)
	{
	case EKzHitResult::Parried:		return TEXT("{green}");
	case EKzHitResult::Blocked:		return TEXT("{cyan}");
	case EKzHitResult::GuardBroken:	return TEXT("{orange}");
	case EKzHitResult::Hit:			return TEXT("{red}");
	default:						return TEXT("{silver}");
	}
}

const TCHAR* KzCombatDebug::GetPhaseName(EKzAttackDebugPhase Phase)
{
	switch (Phase)
	{
	case EKzAttackDebugPhase::Striking:		return TEXT("striking");
	case EKzAttackDebugPhase::Recovering:	return TEXT("recovering");
	default:								return TEXT("winding up");
	}
}

FColor KzCombatDebug::GetPhaseColor(EKzAttackDebugPhase Phase)
{
	switch (Phase)
	{
	case EKzAttackDebugPhase::Striking:		return FColor::Red;
	case EKzAttackDebugPhase::Recovering:	return FColor::Silver;
	default:								return FColor::Yellow;
	}
}

const TCHAR* KzCombatDebug::GetPhaseTag(EKzAttackDebugPhase Phase)
{
	switch (Phase)
	{
	case EKzAttackDebugPhase::Striking:		return TEXT("{red}");
	case EKzAttackDebugPhase::Recovering:	return TEXT("{silver}");
	default:								return TEXT("{yellow}");
	}
}

void KzCombatDebug::DrawAttack(const UKzComboInstance& Instance)
{
	AActor* User = Instance.GetUser();
	AActor* Target = Instance.GetTarget();
	UWorld* World = Instance.GetWorld();
	if (!User || !World)
	{
		return;
	}

	const EKzAttackDebugPhase Phase = Instance.GetAttackDebugPhase();
	const FColor Color = GetPhaseColor(Phase);
	const FString Attack = Instance.GetAttackDebugName();
	const FString Text = Target
		? FString::Printf(TEXT("%s -> %s, %s"), *Attack, *Target->GetActorNameOrLabel(), GetPhaseName(Phase))
		: FString::Printf(TEXT("%s, %s"), *Attack, GetPhaseName(Phase));
	DrawLabel(*User, AttackHeight, Text, Color, 0.0f);
	if (!Target)
	{
		return;
	}

	DrawDebugDirectionalArrow(World, User->GetActorLocation(), Target->GetActorLocation(), 40.0f, Color, false, 0.0f, 0, 3.0f);

	const UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target);
	int32 Frame = 0;
	int32 Frames = 0;
	if (ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_GuardBroken))
	{
		DrawLabel(*Target, DefenseHeight, TEXT("BROKEN"), FColor::Orange, 0.0f);
	}
	else if (GetOpenWindow(*Target, Frame, Frames))
	{
		DrawLabel(*Target, DefenseHeight, FString::Printf(TEXT("PARRY %d/%d"), Frame, Frames), FColor::Green, 0.0f);
	}
	else if (ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_Blocking))
	{
		DrawLabel(*Target, DefenseHeight, TEXT("BLOCK"), FColor::Cyan, 0.0f);
	}
}
#endif