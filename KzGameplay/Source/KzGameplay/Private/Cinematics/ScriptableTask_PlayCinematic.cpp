// Copyright 2026 kirzo

#include "Cinematics/ScriptableTask_PlayCinematic.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "KzCinematicPlayer.h"
#include "LevelSequence.h"

void UScriptableTask_PlayCinematic::BeginTask()
{
	Cinematic = Sequence ? UKzCinematicPlayer::Create(this, Sequence, Enter, Exit) : nullptr;
	if (!Cinematic)
	{
		Finish();
		return;
	}

	Player = GetWorld()->GetFirstPlayerController();
	UKzCinematicSubsystem::PushCinematicMode(Player.Get(), this, Settings);
	Cinematic->OnEnded.AddUObject(this, &ThisClass::HandleEnded);
	Cinematic->Play();
}

void UScriptableTask_PlayCinematic::StopTask()
{
	Cut();
}

void UScriptableTask_PlayCinematic::ResetTask()
{
	Cut();
}

void UScriptableTask_PlayCinematic::HandleEnded(UKzCinematicPlayer* InCinematic, bool bCompleted)
{
	Cinematic = nullptr;
	LeaveCinematicMode();
	Finish();
}

void UScriptableTask_PlayCinematic::Cut()
{
	if (Cinematic)
	{
		Cinematic->OnEnded.RemoveAll(this);
		Cinematic->Stop();
		Cinematic = nullptr;
		LeaveCinematicMode();
	}
}

void UScriptableTask_PlayCinematic::LeaveCinematicMode()
{
	UKzCinematicSubsystem::RemoveCinematicMode(Player.Get(), this);
	Player.Reset();
}

#if WITH_EDITOR
FText UScriptableTask_PlayCinematic::GetDisplayTitle() const
{
	return FText::Format(INVTEXT("Play Cinematic {0}"), Sequence ? FText::FromString(Sequence->GetName()) : INVTEXT("(none)"));
}
#endif