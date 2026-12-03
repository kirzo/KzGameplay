// Copyright 2026 kirzo

#include "Facts/KzFactsDebuggerCategory.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "Facts/KzFactSubsystem.h"
#include "Engine/World.h"

namespace
{
	/** Lines of facts before the rest are only counted. */
	constexpr int32 MaxFacts = 40;
}

FKzFactsDebuggerCategory::FKzFactsDebuggerCategory()
{
	bShowOnlyWithDebugActor = false;
}

TSharedRef<FGameplayDebuggerCategory> FKzFactsDebuggerCategory::MakeInstance()
{
	return MakeShareable(new FKzFactsDebuggerCategory());
}

void FKzFactsDebuggerCategory::DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext)
{
	const UKzFactSubsystem* Facts = UKzFactSubsystem::Get(CanvasContext.World.Get());
	if (!Facts)
	{
		CanvasContext.Printf(TEXT("{red}No fact subsystem."));
		return;
	}

	TArray<TPair<FGameplayTag, int32>> Sorted = Facts->GetFacts().Array();
	Sorted.Sort([](const TPair<FGameplayTag, int32>& A, const TPair<FGameplayTag, int32>& B) { return A.Key.GetTagName().LexicalLess(B.Key.GetTagName()); });

	CanvasContext.Printf(TEXT("{green}Facts {white}%d, {cyan}profile ones in cyan"), Sorted.Num());
	for (int32 Index = 0; Index < FMath::Min(Sorted.Num(), MaxFacts); ++Index)
	{
		const TPair<FGameplayTag, int32>& Fact = Sorted[Index];
		CanvasContext.Printf(TEXT("  %s%s {white}%d"), UKzFactSubsystem::IsProfileFact(Fact.Key) ? TEXT("{cyan}") : TEXT("{yellow}"), *Fact.Key.ToString(), Fact.Value);
	}
	if (Sorted.Num() > MaxFacts)
	{
		CanvasContext.Printf(TEXT("  {white}and %d more"), Sorted.Num() - MaxFacts);
	}

	CanvasContext.Printf(TEXT("{green}Changes{white}, newest first"));
	const TArray<FKzFactChange>& History = Facts->GetHistory();
	const double Now = FPlatformTime::Seconds();
	for (int32 Index = History.Num() - 1; Index >= 0; --Index)
	{
		const FKzFactChange& Change = History[Index];
		CanvasContext.Printf(TEXT("  {cyan}%.1f s ago {yellow}%s {white}%d -> %d  {cyan}%s"), Now - Change.Time, *Change.Fact.ToString(), Change.OldCount, Change.NewCount, *Change.Instigator);
	}
}
#endif