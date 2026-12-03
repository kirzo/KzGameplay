// Copyright 2026 kirzo

#include "Save/KzSaveIndicatorWidget.h"
#include "Save/KzSaveSubsystem.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UKzSaveIndicatorWidget::NativeConstruct()
{
	Super::NativeConstruct();

	bShown = false;
	Indicator->SetVisibility(ESlateVisibility::Collapsed);

	if (UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(this))
	{
		Save->OnSaveStarted.AddUniqueDynamic(this, &ThisClass::HandleSaveStarted);
		Save->OnSaveFinished.AddUniqueDynamic(this, &ThisClass::HandleSaveFinished);
		if (Save->IsSaving())
		{
			HandleSaveStarted(Save->GetCurrentSlot());
		}
	}
}

void UKzSaveIndicatorWidget::NativeDestruct()
{
	if (UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(this))
	{
		Save->OnSaveStarted.RemoveDynamic(this, &ThisClass::HandleSaveStarted);
		Save->OnSaveFinished.RemoveDynamic(this, &ThisClass::HandleSaveFinished);
	}
	if (const UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(HideTimer);
	}

	Super::NativeDestruct();
}

void UKzSaveIndicatorWidget::OnShowIndicator_Implementation()
{
	Indicator->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UKzSaveIndicatorWidget::OnHideIndicator_Implementation()
{
	Indicator->SetVisibility(ESlateVisibility::Collapsed);
}

void UKzSaveIndicatorWidget::HandleSaveStarted(const FString& SavedSlot)
{
	GetWorld()->GetTimerManager().ClearTimer(HideTimer);
	if (!bShown)
	{
		bShown = true;
		ShowTime = FPlatformTime::Seconds();
		OnShowIndicator();
	}
}

void UKzSaveIndicatorWidget::HandleSaveFinished(const FString& SavedSlot, bool bSuccess)
{
	const double Remaining = MinVisibleTime - (FPlatformTime::Seconds() - ShowTime);
	if (Remaining > 0.0)
	{
		GetWorld()->GetTimerManager().SetTimer(HideTimer, this, &ThisClass::TryHide, static_cast<float>(Remaining));
	}
	else
	{
		TryHide();
	}
}

void UKzSaveIndicatorWidget::TryHide()
{
	const UKzSaveSubsystem* Save = UKzSaveSubsystem::Get(this);
	if (bShown && !(Save && Save->IsSaving()))
	{
		bShown = false;
		OnHideIndicator();
	}
}