// Copyright 2026 kirzo

#include "Combat/KzCombatDebug.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "Abilities/KzAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Combat/KzCombatLibrary.h"
#include "Combat/KzCombatTags.h"
#include "Combat/KzDefenseGraph.h"
#include "Combat/KzDefenseNodes.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "UObject/ObjectKey.h"

// Named, not anonymous: unity builds put it beside files with locals of the same names
namespace KzCombatDebug
{
	TAutoConsoleVariable<bool> CVarDraw(TEXT("kz.Combat.Draw"), false, TEXT("Draws combat in the world: an arrow from each attacker to its target, yellow winding up, red striking, grey recovering; over the target, whether it blocks or is in a Tag Time window; and each hit's result with its timing against a Tag Time node."));

	/** Frames as Tag Time counts them, an FKzAnimTime without an animation. */
	constexpr double FramesPerSecond = 30.0;

	/** How far a tag can come from a hit to say how early or late it was. */
	constexpr double TimingMargin = 0.5;

	constexpr int32 MaxHits = 32;

	/** Above the top of the capsule: what an attack is doing, how its target defends, a hit's timing and its result. */
	constexpr float AttackHeight = 25.0f;
	constexpr float DefenseHeight = 50.0f;
	constexpr float TimingHeight = 80.0f;
	constexpr float ResultHeight = 105.0f;
	constexpr float ResultTime = 1.0f;

	struct FTagCheck
	{
		FGameplayTag Tag;
		TOptional<double> Age;
		double Limit = 0.0;
		double Time = 0.0;
	};

	TArray<FKzCombatDebugHit> Hits;
	TMap<TObjectKey<AActor>, FTagCheck> TagChecks;
	double CategoryShownAt = -1.0;

	int32 CountFrames(double Seconds)
	{
		return FMath::Max(FMath::CeilToInt(Seconds * FramesPerSecond - UE_KINDA_SMALL_NUMBER), 1);
	}

	/** The frame of Frames that Seconds fall in, from 1. */
	int32 GetFrame(double Seconds, int32 Frames)
	{
		return FMath::Clamp(FMath::FloorToInt(Seconds * FramesPerSecond) + 1, 1, Frames);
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
	const FKzDefenseNode_Defend* Defend = Hit.Result == EKzHitResult::Defended ? Hit.Defense.GetDefend() : nullptr;
	FKzCombatDebugHit& Entry = Hits.AddDefaulted_GetRef();
	Entry.Time = World->GetTimeSeconds();
	Entry.Attacker = Attacker;
	Entry.Target = Target;
	Entry.Attack = Attack;
	Entry.Result = Hit.Result;
	Entry.ResultName = Hit.Result == EKzHitResult::Hit ? TEXT("HIT") : Defend ? Defend->Defense.GetTagLeafName().ToString().ToUpper() : TEXT("IGNORED");
	Entry.ResultColor = Hit.Result == EKzHitResult::Hit ? FColor::Red : Defend ? Defend->Color.ToFColor(true) : FColor::Silver;
	Entry.bGuard = GuardBefore.Points > 0;
	Entry.GuardBefore = GuardBefore.Remaining;
	Entry.GuardAfter = UKzCombatLibrary::GetGuard(Target).Remaining;

	// Read while resolving this hit
	if (const FTagCheck* Check = TagChecks.Find(Target); Check && Check->Time == Entry.Time)
	{
		if (!Check->Age.IsSet())
		{
			Entry.AwaitedTag = Check->Tag;
		}
		else if (Check->Age.GetValue() <= Check->Limit)
		{
			const int32 Frames = CountFrames(Check->Limit);
			Entry.Timing = FString::Printf(TEXT("frame %d of %d"), GetFrame(Check->Age.GetValue(), Frames), Frames);
		}
		else if (Check->Age.GetValue() - Check->Limit <= TimingMargin)
		{
			Entry.Timing = FString::Printf(TEXT("%s %d f early"), *Check->Tag.GetTagLeafName().ToString(), CountFrames(Check->Age.GetValue() - Check->Limit));
		}
	}

	if (IsDrawing())
	{
		DrawLabel(*Target, ResultHeight, Entry.ResultName, Entry.ResultColor, ResultTime, 1.5f);
		if (!Entry.Timing.IsEmpty())
		{
			DrawLabel(*Target, TimingHeight, Entry.Timing, Entry.ResultColor, ResultTime);
		}
	}
}

void KzCombatDebug::TagTimeChecked(const AActor& Defender, FGameplayTag Tag, TOptional<double> Age, double Limit)
{
	if (const UWorld* World = Defender.GetWorld())
	{
		TagChecks.Add(&Defender, { Tag, Age, Limit, World->GetTimeSeconds() });
	}
}

void KzCombatDebug::TagGained(AActor& Avatar, FGameplayTag Tag)
{
	const UWorld* World = Avatar.GetWorld();
	if (!World)
	{
		return;
	}

	// The hits it came too late for
	const double Now = World->GetTimeSeconds();
	for (FKzCombatDebugHit& Hit : Hits)
	{
		if (Hit.AwaitedTag == Tag && Hit.Target.Get() == &Avatar && Now - Hit.Time <= TimingMargin)
		{
			Hit.AwaitedTag = FGameplayTag();
			Hit.Timing = FString::Printf(TEXT("%s %d f late"), *Tag.GetTagLeafName().ToString(), CountFrames(Now - Hit.Time));
			if (IsDrawing())
			{
				DrawLabel(Avatar, TimingHeight, Hit.Timing, Hit.ResultColor, ResultTime);
			}
		}
	}
}

TConstArrayView<FKzCombatDebugHit> KzCombatDebug::GetHits()
{
	return Hits;
}

bool KzCombatDebug::GetOpenWindow(const AActor& Defender, FGameplayTag& OutTag, int32& OutFrame, int32& OutFrames)
{
	const UKzAbilitySystemComponent* ASC = Cast<UKzAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(&Defender));
	if (!ASC)
	{
		return false;
	}

	TArray<const UKzDefenseGraph*> Graphs;
	UKzDefenseGraph::GetDefenderGraphs(Defender, Graphs);
	for (const UKzDefenseGraph* Graph : Graphs)
	{
		const FKzGraphData& Data = Graph->GetData();
		for (int32 Node = 0; Node < Data.NumNodes(); ++Node)
		{
			const FKzDefenseNode_TagTime* TagTime = Data.GetNode<FKzDefenseNode_TagTime>(Node);
			if (!TagTime || TagTime->Of != EKzDefenseSide::Defender || !TagTime->Tag.IsValid())
			{
				continue;
			}

			const TOptional<double> Age = ASC->GetTagAge(TagTime->Tag);
			const double Limit = TagTime->AtMost.ToSeconds(nullptr);
			if (Age.IsSet() && Age.GetValue() <= Limit)
			{
				OutTag = TagTime->Tag;
				OutFrames = CountFrames(Limit);
				OutFrame = GetFrame(Age.GetValue(), OutFrames);
				return true;
			}
		}
	}
	return false;
}

FString KzCombatDebug::GetColorTag(const FColor& Color)
{
	static const TPair<const TCHAR*, FColor> Named[] =
	{
		{ TEXT("white"), FColor::White }, { TEXT("red"), FColor::Red }, { TEXT("green"), FColor::Green }, { TEXT("blue"), FColor::Blue },
		{ TEXT("yellow"), FColor::Yellow }, { TEXT("cyan"), FColor::Cyan }, { TEXT("magenta"), FColor::Magenta }, { TEXT("orange"), FColor::Orange },
		{ TEXT("silver"), FColor::Silver }
	};

	const TCHAR* Nearest = TEXT("white");
	int32 NearestDistance = MAX_int32;
	for (const TPair<const TCHAR*, FColor>& Each : Named)
	{
		const int32 R = Color.R - Each.Value.R;
		const int32 G = Color.G - Each.Value.G;
		const int32 B = Color.B - Each.Value.B;
		if (const int32 Distance = R * R + G * G + B * B; Distance < NearestDistance)
		{
			Nearest = Each.Key;
			NearestDistance = Distance;
		}
	}
	return FString::Printf(TEXT("{%s}"), Nearest);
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
	FGameplayTag Window;
	int32 Frame = 0;
	int32 Frames = 0;
	if (ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_GuardBroken))
	{
		DrawLabel(*Target, DefenseHeight, TEXT("BROKEN"), FColor::Orange, 0.0f);
	}
	else if (GetOpenWindow(*Target, Window, Frame, Frames))
	{
		DrawLabel(*Target, DefenseHeight, FString::Printf(TEXT("%s %d/%d"), *Window.GetTagLeafName().ToString().ToUpper(), Frame, Frames), FColor::Green, 0.0f);
	}
	else if (ASC && ASC->HasMatchingGameplayTag(KzTags::Combat::State_Blocking))
	{
		DrawLabel(*Target, DefenseHeight, TEXT("BLOCK"), FColor::Cyan, 0.0f);
	}
}
#endif