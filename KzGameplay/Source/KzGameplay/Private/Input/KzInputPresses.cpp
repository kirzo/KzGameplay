// Copyright 2026 kirzo

#include "Input/KzInputPresses.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/Actor.h"
#include "Input/KzInputHandlerComponent.h"

bool FKzInputPresses::Begin(const AActor* Pawn, const FKzInputPressSettings& Settings)
{
	Pressed = 0;
	bMatched = false;
	if (!Pawn || !Pawn->FindComponentByClass<UKzInputHandlerComponent>())
	{
		return false;
	}

	PressNext(Pawn, Settings);
	while (Settings.NextWhen.IsEmpty() && Pressed < Settings.Inputs.Num())
	{
		PressNext(Pawn, Settings);
	}
	return true;
}

void FKzInputPresses::Update(const AActor* Pawn, const FKzInputPressSettings& Settings)
{
	if (!Settings.bLoop && Pressed >= Settings.Inputs.Num())
	{
		return;
	}

	const UAbilitySystemComponent* AbilitySystem = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
	const bool bMatches = AbilitySystem && Settings.NextWhen.Matches(AbilitySystem->GetOwnedGameplayTags());
	if (bMatches && !bMatched)
	{
		PressNext(Pawn, Settings);
	}
	bMatched = bMatches;
}

void FKzInputPresses::End(const AActor* Pawn, const FKzInputPressSettings& Settings)
{
	const bool bHolding = Settings.bHoldLast && !Settings.bLoop && Pressed > 0 && Pressed == Settings.Inputs.Num();
	if (UKzInputHandlerComponent* InputHandler = bHolding && Pawn ? Pawn->FindComponentByClass<UKzInputHandlerComponent>() : nullptr)
	{
		InputHandler->ReleaseInput(Settings.Inputs.Last());
	}
	Pressed = 0;
}

bool FKzInputPresses::IsDone(const FKzInputPressSettings& Settings) const
{
	return !Settings.bLoop && Pressed >= Settings.Inputs.Num() && (!Settings.bHoldLast || Settings.Inputs.IsEmpty());
}

void FKzInputPresses::PressNext(const AActor* Pawn, const FKzInputPressSettings& Settings)
{
	UKzInputHandlerComponent* InputHandler = Pawn ? Pawn->FindComponentByClass<UKzInputHandlerComponent>() : nullptr;
	const int32 Num = Settings.Inputs.Num();
	if (!InputHandler || Num == 0 || (!Settings.bLoop && Pressed >= Num))
	{
		return;
	}

	const FGameplayTag Input = Settings.Inputs[Pressed++ % Num];
	InputHandler->PressInput(Input);

	const bool bHold = Settings.bHoldLast && !Settings.bLoop && Pressed == Num;
	if (!bHold)
	{
		InputHandler->ReleaseInput(Input);
	}
}

FString FKzInputPresses::Describe(const FKzInputPressSettings& Settings)
{
	const FString Names = FString::JoinBy(Settings.Inputs, TEXT(" -> "), [](const FGameplayTag& Input) { return Input.ToString(); });
	return FString::Printf(TEXT("%s %s"), Settings.bLoop ? TEXT("Press (loop)") : Settings.bHoldLast ? TEXT("Hold") : TEXT("Press"), *Names);
}