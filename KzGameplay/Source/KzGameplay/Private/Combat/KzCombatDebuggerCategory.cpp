// Copyright 2026 kirzo

#include "Combat/KzCombatDebuggerCategory.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "Combat/KzCombatDebug.h"
#include "Combat/KzCombatLibrary.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UObject/UObjectIterator.h"

namespace
{
	constexpr int32 MaxHitsShown = 8;

	FString GetFighterName(const AActor* Actor)
	{
		return Actor ? Actor->GetActorNameOrLabel() : FString(TEXT("gone"));
	}

	FString DescribeAttack(const UKzComboInstance& Instance)
	{
		const EKzAttackDebugPhase Phase = Instance.GetAttackDebugPhase();
		return FString::Printf(TEXT("%s  %s%s"), *Instance.GetAttackDebugName(), KzCombatDebug::GetPhaseTag(Phase), KzCombatDebug::GetPhaseName(Phase));
	}
}

FKzCombatDebuggerCategory::FKzCombatDebuggerCategory()
{
	bShowOnlyWithDebugActor = false;
}

TSharedRef<FGameplayDebuggerCategory> FKzCombatDebuggerCategory::MakeInstance()
{
	return MakeShareable(new FKzCombatDebuggerCategory());
}

void FKzCombatDebuggerCategory::CollectData(APlayerController* OwnerPC, AActor* DebugActor)
{
	Fighter = DebugActor ? DebugActor : OwnerPC ? OwnerPC->GetPawn() : nullptr;
}

void FKzCombatDebuggerCategory::DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext)
{
	KzCombatDebug::MarkCategoryShown();

	const AActor* Actor = Fighter.Get();
	const UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	if (!World)
	{
		CanvasContext.Printf(TEXT("{red}Select a character, or possess one."));
		return;
	}
	CanvasContext.Printf(TEXT("{green}Combat of {white}%s"), *Actor->GetActorNameOrLabel());

	const FKzGuardInfo Guard = UKzCombatLibrary::GetGuard(Actor);
	if (Guard.Points > 0)
	{
		const TCHAR* State = Guard.bBroken ? TEXT("{orange}broken") : Guard.bRaised ? TEXT("{cyan}raised") : TEXT("{silver}down");
		CanvasContext.Printf(TEXT("Guard {yellow}%.1f / %d{white}, %s"), Guard.Remaining, Guard.Points, State);
	}
	else
	{
		CanvasContext.Printf(TEXT("Guard {silver}none that wears"));
	}

	int32 Frame = 0;
	int32 Frames = 0;
	bool bOnRelease = false;
	const FString Window = KzCombatDebug::GetOpenWindow(*Actor, Frame, Frames) ? FString::Printf(TEXT("{green}open, frame %d of %d"), Frame, Frames) : FString(TEXT("{silver}closed"));
	const FString ParryOn = KzCombatDebug::GetParryOn(*Actor, bOnRelease) ? FString::Printf(TEXT("{white}, Parry On {yellow}%s"), bOnRelease ? TEXT("Release") : TEXT("Raise")) : FString();
	CanvasContext.Printf(TEXT("Parry window %s%s"), *Window, *ParryOn);

	// The attacks going on in this world: its own and those going for it
	FString Target = TEXT("{silver}none");
	TArray<FString> Attackers;
	for (TObjectIterator<UKzComboInstance> It; It; ++It)
	{
		const UKzComboInstance* Instance = *It;
		const AActor* User = Instance->IsRunning() && Instance->GetWorld() == World ? Instance->GetUser() : nullptr;
		if (!User)
		{
			continue;
		}

		const AActor* Targeted = Instance->GetTarget();
		if (User == Actor)
		{
			Target = FString::Printf(TEXT("{white}%s  %s"), Targeted ? *Targeted->GetActorNameOrLabel() : TEXT("no one"), *DescribeAttack(*Instance));
		}
		else if (Targeted == Actor)
		{
			Attackers.Add(FString::Printf(TEXT("  {white}%s  %s"), *User->GetActorNameOrLabel(), *DescribeAttack(*Instance)));
		}
	}
	CanvasContext.Printf(TEXT("Target %s"), *Target);
	CanvasContext.Printf(TEXT("Attacked by%s"), Attackers.IsEmpty() ? TEXT(" {silver}no one") : TEXT(""));
	for (const FString& Attacker : Attackers)
	{
		CanvasContext.Print(Attacker);
	}

	CanvasContext.Printf(TEXT("Last hits"));
	const TConstArrayView<FKzCombatDebugHit> Hits = KzCombatDebug::GetHits();
	const double Now = World->GetTimeSeconds();
	int32 Shown = 0;
	for (int32 Index = Hits.Num() - 1; Index >= 0 && Shown < MaxHitsShown; --Index)
	{
		const FKzCombatDebugHit& Hit = Hits[Index];
		const AActor* Attacker = Hit.Attacker.Get();
		const AActor* Defender = Hit.Target.Get();
		if ((Attacker != Actor && Defender != Actor) || Hit.Time > Now)
		{
			continue;
		}

		TArray<FString> Details;
		if (Hit.bGuard && (Hit.Result == EKzHitResult::Blocked || Hit.Result == EKzHitResult::GuardBroken))
		{
			Details.Add(FString::Printf(TEXT("guard %.1f -> %.1f"), Hit.GuardBefore, Hit.GuardAfter));
		}
		if (!Hit.Timing.IsEmpty())
		{
			Details.Add(Hit.Timing);
		}
		CanvasContext.Printf(TEXT("  {silver}%.1f s  {white}%s -> %s  %s  %s%s{white}  %s"), Now - Hit.Time, *GetFighterName(Attacker), *GetFighterName(Defender), *Hit.Attack,
			KzCombatDebug::GetResultTag(Hit.Result), KzCombatDebug::GetResultName(Hit.Result), *FString::Join(Details, TEXT(", ")));
		++Shown;
	}
	if (Shown == 0)
	{
		CanvasContext.Printf(TEXT("  {silver}none yet"));
	}
}
#endif