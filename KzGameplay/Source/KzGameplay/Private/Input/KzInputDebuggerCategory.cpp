// Copyright 2026 kirzo

#include "Input/KzInputDebuggerCategory.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "Abilities/KzAbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Input/KzInputDebug.h"
#include "Input/KzInputHandlerComponent.h"
#include "Input/KzInputProfile.h"
#include "Input/KzInputTags.h"

// Named, not anonymous: unity builds put it beside files with locals of the same names
namespace KzInputDebugView
{
	constexpr int32 MaxEventsShown = 10;

	/** Frames as the Input Buffer and Cancel Windows count them. */
	constexpr double FramesPerSecond = 30.0;

	/** Past this, the gap between two events no longer tells a sequence. */
	constexpr double MaxGapShown = 1.0;

	constexpr float ColumnGap = 20.0f;

	/** How long a full Move draws, in cm, and how far over the feet. */
	constexpr float ArrowLength = 100.0f;
	constexpr float ArrowHeight = 5.0f;

	using FRow = TArray<FString>;

	int32 CountFrames(double Seconds)
	{
		return FMath::RoundToInt32(Seconds * FramesPerSecond);
	}

	bool IsSame(const FVector& A, const FVector& B)
	{
		return A.Equals(B, 0.005);
	}

	FString FormatValue(const FVector& Value)
	{
		return FMath::IsNearlyZero(Value.Z) ? FString::Printf(TEXT("(%.2f, %.2f)"), Value.X, Value.Y) : FString::Printf(TEXT("(%.2f, %.2f, %.2f)"), Value.X, Value.Y, Value.Z);
	}

	FString GetModifierName(const UKzInputModifier& Modifier)
	{
		FString Name = KzInputDebug::GetDebugName(&Modifier);
		Name.RemoveFromStart(TEXT("KzInputModifier_"));
		return Name;
	}

	/** Prints rows as columns, each as wide as its widest cell. */
	void PrintTable(FGameplayDebuggerCanvasContext& CanvasContext, const TArray<FRow>& Rows)
	{
		TArray<float> Widths;
		for (const FRow& Row : Rows)
		{
			Widths.SetNumZeroed(FMath::Max(Widths.Num(), Row.Num()));
			for (int32 Column = 0; Column < Row.Num(); ++Column)
			{
				float SizeX = 0.0f;
				float SizeY = 0.0f;
				CanvasContext.MeasureString(Row[Column], SizeX, SizeY);
				Widths[Column] = FMath::Max(Widths[Column], SizeX);
			}
		}

		for (const FRow& Row : Rows)
		{
			float X = CanvasContext.CursorX;
			for (int32 Column = 0; Column < Row.Num(); ++Column)
			{
				if (!Row[Column].IsEmpty())
				{
					CanvasContext.PrintAt(X, CanvasContext.CursorY, Row[Column]);
				}
				X += Widths[Column] + ColumnGap;
			}
			CanvasContext.MoveToNewLine();
		}
	}

	FString DescribeOutcome(const FKzInputDebugEvent& Entry)
	{
		switch (Entry.Outcome)
		{
		case EKzInputDebugOutcome::Ignored:
			return FString::Printf(TEXT("{red}ignored (%s)"), *Entry.Detail);
		case EKzInputDebugOutcome::Activated:
			return FString::Printf(TEXT("{green}activated %s"), *Entry.Detail);
		case EKzInputDebugOutcome::Heard:
			return FString::Printf(TEXT("{cyan}heard by %s"), *Entry.Detail);
		case EKzInputDebugOutcome::SentEvent:
			return FString::Printf(TEXT("{cyan}event %s"), *Entry.Detail);
		case EKzInputDebugOutcome::Kept:
			return TEXT("{orange}kept");
		case EKzInputDebugOutcome::Replayed:
			return FString::Printf(TEXT("{orange}kept, replayed %df later"), CountFrames(Entry.ResolvedAt - Entry.Time));
		case EKzInputDebugOutcome::Dropped:
			return FString::Printf(TEXT("{orange}kept, {silver}let go %df later"), CountFrames(Entry.ResolvedAt - Entry.Time));
		default:
			return Entry.Kind == EKzInputDebugKind::Press ? TEXT("{silver}unused") : TEXT("");
		}
	}

	FString DescribeEvent(const FKzInputDebugEvent& Entry)
	{
		const FString InputName = Entry.InputTag.ToString();
		switch (Entry.Kind)
		{
		case EKzInputDebugKind::Ignore:
			return FString::Printf(TEXT("{silver}%s %s + %s p%d"), Entry.bIgnore ? TEXT("ignore") : TEXT("allow"), *InputName, *Entry.Detail, Entry.Priority);
		case EKzInputDebugKind::Unignore:
			return FString::Printf(TEXT("{silver}ignore %s - %s"), *InputName, *Entry.Detail);
		case EKzInputDebugKind::ProfilePushed:
			return FString::Printf(TEXT("{silver}profile %s pushed"), *Entry.Detail);
		case EKzInputDebugKind::ProfileRemoved:
			return FString::Printf(TEXT("{silver}profile %s removed"), *Entry.Detail);
		case EKzInputDebugKind::ProfileBase:
			return FString::Printf(TEXT("{silver}profile %s base"), *Entry.Detail);
		default:
			break;
		}

		const bool bPress = Entry.Kind == EKzInputDebugKind::Press;
		const TCHAR* Verb = Entry.bAnalog ? (bPress ? TEXT("start") : TEXT("end")) : (bPress ? TEXT("press") : TEXT("release"));
		return FString::Printf(TEXT("{white}%s {silver}%s  %s%s"), *InputName, Verb, *DescribeOutcome(Entry), Entry.bInjected ? TEXT("  {silver}injected") : TEXT(""));
	}
}

FKzInputDebuggerCategory::FKzInputDebuggerCategory()
{
	bShowOnlyWithDebugActor = false;
}

TSharedRef<FGameplayDebuggerCategory> FKzInputDebuggerCategory::MakeInstance()
{
	return MakeShareable(new FKzInputDebuggerCategory());
}

void FKzInputDebuggerCategory::CollectData(APlayerController* OwnerPC, AActor* DebugActor)
{
	Avatar = DebugActor ? DebugActor : OwnerPC ? OwnerPC->GetPawn() : nullptr;
}

void FKzInputDebuggerCategory::DrawData(APlayerController* OwnerPC, FGameplayDebuggerCanvasContext& CanvasContext)
{
	using namespace KzInputDebugView;

	const AActor* Actor = Avatar.Get();
	const UKzInputHandlerComponent* Handler = Actor ? Actor->FindComponentByClass<UKzInputHandlerComponent>() : nullptr;
	UWorld* World = Actor ? Actor->GetWorld() : nullptr;
	if (!Handler || !World)
	{
		CanvasContext.Printf(TEXT("{red}Select a pawn with a Kz Input Handler, or possess one."));
		return;
	}
	const UKzAbilitySystemComponent* ASC = Cast<UKzAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor));

	const APawn* Pawn = Cast<APawn>(Actor);
	const AController* Controller = Pawn ? Pawn->GetController() : nullptr;
	const TCHAR* Driver = !Controller ? TEXT("no controller") : Controller->IsPlayerController() ? TEXT("player, device") : TEXT("AI, injected");

	// Its inputs: whatever its profiles declare, then anything else it holds state for
	TArray<FString> Profiles;
	TArray<FGameplayTag> Tags;
	for (const auto& Layer : Handler->ActiveProfiles)
	{
		FString& Label = Profiles.Add_GetRef(FString::Printf(TEXT("{white}%s"), *GetNameSafe(Layer.Profile)));
		if (Layer.bIsBase)
		{
			Label += TEXT(" {silver}base");
		}
		if (Layer.PushCount > 0)
		{
			Label += FString::Printf(TEXT(" {silver}x%d"), Layer.PushCount);
		}

		if (Layer.Profile)
		{
			for (const FKzInputAction& Action : Layer.Profile->InputActions)
			{
				if (Action.InputTag.IsValid())
				{
					Tags.AddUnique(Action.InputTag);
				}
			}
		}
	}
	for (const auto& Pair : Handler->IgnoreInputStacks)
	{
		Tags.AddUnique(Pair.Key);
	}
	for (const auto& Pair : Handler->ModifierStacks)
	{
		Tags.AddUnique(Pair.Key);
	}
	for (const auto& Pair : Handler->RawInputs)
	{
		Tags.AddUnique(Pair.Key);
	}
	if (ASC)
	{
		for (const FGameplayTag& Tag : ASC->PressedInputTags)
		{
			Tags.AddUnique(Tag);
		}
	}

	CanvasContext.Printf(TEXT("{green}Input of {white}%s  {silver}%s    {green}Profiles %s"), *Actor->GetActorNameOrLabel(), Driver,
		Profiles.IsEmpty() ? TEXT("{silver}none") : *FString::Join(Profiles, TEXT("{silver}, ")));

	TArray<FRow> Rows;
	TArray<FRow> IdleRows;
	for (const FGameplayTag& Tag : Tags)
	{
		const FKzInputAction* Config = Handler->FindActionConfig(Tag);
		const bool bAnalog = Config ? Config->Routing == EKzInputRouting::Analog : Handler->RawInputs.Contains(Tag);
		const FVector Raw = Handler->GetRawInput(Tag);
		const bool bMoving = bAnalog && !Raw.IsNearlyZero();
		const bool bHeld = ASC && ASC->PressedInputTags.Contains(Tag);

		const TCHAR* State = Handler->IsInputIgnored(Tag) ? TEXT("{red}ignored") : bMoving ? TEXT("{yellow}axis") : bHeld ? TEXT("{yellow}held") : nullptr;
		const TCHAR* Ink = State ? TEXT("{white}") : TEXT("{silver}");

		// Raw, then what the stack made of it, then what it would make of it with nothing ignoring or taking it
		FString Value;
		if (bMoving)
		{
			const FVector Out = Handler->GetProcessedInput(Tag);
			const FVector Want = Handler->GetIntendedInput(Tag);
			Value = TEXT("{yellow}") + FormatValue(Raw);
			if (!IsSame(Out, Raw))
			{
				Value += TEXT(" {white}> {yellow}") + FormatValue(Out);
			}
			if (!IsSame(Want, Out))
			{
				Value += TEXT("  {orange}want ") + FormatValue(Want);
			}
		}

		// The one that rules first, then those under it
		FString Ignore;
		if (const auto* Stack = Handler->IgnoreInputStacks.Find(Tag))
		{
			TArray<FString> Entries;
			Stack->ForEachSorted([&Entries](bool bIgnore, const FName& Source, int32 Priority)
				{
					const TCHAR* Color = !Entries.IsEmpty() ? TEXT("{silver}") : bIgnore ? TEXT("{red}") : TEXT("{green}");
					Entries.Add(FString::Printf(TEXT("%s%s p%d%s"), Color, *Source.ToString(), Priority, bIgnore ? TEXT("") : TEXT(" allow")));
				});
			Ignore = FString::Join(Entries, TEXT("{silver}, "));
		}

		FString Modifiers;
		if (const FKzInputModifierStack* Stack = Handler->ModifierStacks.Find(Tag))
		{
			TArray<FString> Names;
			for (const UKzInputModifier* Modifier : Stack->GetModifiers())
			{
				if (Modifier)
				{
					Names.Add(GetModifierName(*Modifier));
				}
			}
			Modifiers = Ink + FString::Join(Names, TEXT(" > "));
		}

		(State ? Rows : IdleRows).Add(FRow{ Ink + Tag.ToString(), State ? State : TEXT("{silver}idle"), Value, Ignore, Modifiers });
	}

	if (!Rows.IsEmpty() || !IdleRows.IsEmpty())
	{
		Rows.Insert(FRow{ TEXT("{silver}input"), TEXT("{silver}state"), TEXT("{silver}value"), TEXT("{silver}ignore"), TEXT("{silver}modifiers") }, 0);
		Rows.Append(IdleRows);
		PrintTable(CanvasContext, Rows);
	}

	if (ASC && ASC->KeptInput.IsValid())
	{
		CanvasContext.Printf(TEXT("{green}Kept {orange}%s {silver}%.2f s"), *ASC->KeptInput.ToString(), ASC->KeptAge);
	}

	CanvasContext.Printf(TEXT("{green}Last events"));
	const TConstArrayView<FKzInputDebugEvent> Events = KzInputDebug::GetEvents(Actor);
	const double Now = World->GetRealTimeSeconds();
	const int32 First = FMath::Max(Events.Num() - MaxEventsShown, 0);
	TArray<FRow> EventRows;
	for (int32 Index = Events.Num() - 1; Index >= First; --Index)
	{
		const FKzInputDebugEvent& Entry = Events[Index];
		const double Gap = Index > 0 ? Entry.Time - Events[Index - 1].Time : MaxGapShown;
		EventRows.Add(FRow{ FString::Printf(TEXT("  {silver}%.1f s"), Now - Entry.Time), Gap < MaxGapShown ? FString::Printf(TEXT("{silver}+%df"), CountFrames(Gap)) : FString(),
			DescribeEvent(Entry) });
	}
	if (EventRows.IsEmpty())
	{
		CanvasContext.Printf(TEXT("  {silver}none yet"));
	}
	PrintTable(CanvasContext, EventRows);

	// Where Move takes it, and where it is asked to go when that differs
	const FVector MoveOut = Handler->GetProcessedInput(KzTags::Input::Move);
	const FVector MoveWant = Handler->GetIntendedInput(KzTags::Input::Move);
	const FVector Feet = Actor->GetActorLocation() + FVector(0.0, 0.0, ArrowHeight - Actor->GetSimpleCollisionHalfHeight());
	if (!MoveOut.IsNearlyZero())
	{
		DrawDebugDirectionalArrow(World, Feet, Feet + MoveOut * ArrowLength, 40.0f, FColor::Green, false, 0.0f, SDPG_World, 3.0f);
	}
	if (!MoveWant.IsNearlyZero() && !IsSame(MoveWant, MoveOut))
	{
		DrawDebugDirectionalArrow(World, Feet, Feet + MoveWant * ArrowLength, 40.0f, FColor::Yellow, false, 0.0f, SDPG_World, 2.0f);
	}
}
#endif