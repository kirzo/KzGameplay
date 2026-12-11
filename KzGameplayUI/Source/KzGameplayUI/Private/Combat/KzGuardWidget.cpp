// Copyright 2026 kirzo

#include "Combat/KzGuardWidget.h"

#include "Combat/KzCombatLibrary.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/VerticalBoxSlot.h"
#include "GameFramework/Pawn.h"

void UKzGuardPointWidget::ShowPoint_Implementation(float InFill, EKzGuardPointState State)
{
	if (Fill)
	{
		Fill->SetPercent(InFill);
		Fill->SetFillColorAndOpacity(State == EKzGuardPointState::Partial ? PartialColor : FullColor);
	}
	if (Broken)
	{
		Broken->SetVisibility(State == EKzGuardPointState::Broken ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

void UKzGuardWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

#if WITH_EDITORONLY_DATA
	if (IsDesignTime())
	{
		Show(PreviewPoints, PreviewRemaining, PreviewNext, bPreviewBroken, 0.4f);
	}
#endif
}

void UKzGuardWidget::NativeConstruct()
{
	Super::NativeConstruct();

	if (!IsDesignTime())
	{
		Refresh();
	}
}

void UKzGuardWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!IsDesignTime())
	{
		Refresh();
	}
}

void UKzGuardWidget::Refresh()
{
	const APawn* Pawn = GetOwningPlayerPawn();
	const FKzGuardInfo Info = UKzCombatLibrary::GetGuard(Pawn);
	Show(Info.Points, Info.Remaining, Info.Next, Info.bBroken, Info.BrokenProgress);

	// Not on a new pawn or item, whose guard only looks changed
	if (Pawn && Pawn == LastPawn.Get() && Info.Points == LastPoints)
	{
		if (Info.bBroken && !bLastBroken)
		{
			OnGuardBroken();
		}
		else if (!Info.bBroken && bLastBroken)
		{
			OnGuardRestored();
		}
		else if (Info.Remaining < LastRemaining)
		{
			OnGuardHit();
		}
	}
	LastPawn = Pawn;
	LastPoints = Info.Points;
	LastRemaining = Info.Remaining;
	bLastBroken = Info.bBroken;
}

void UKzGuardWidget::Show(int32 Count, float Remaining, float Next, bool bBroken, float BrokenProgress)
{
	if (BrokenBar)
	{
		BrokenBar->SetVisibility(bBroken ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		BrokenBar->SetPercent(BrokenProgress);
	}
	if (!Points)
	{
		return;
	}
	Points->SetVisibility(Count > 0 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);

	if (Points->GetChildrenCount() != Count && PointClass)
	{
		Points->ClearChildren();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			UKzGuardPointWidget* Point = CreateWidget<UKzGuardPointWidget>(this, PointClass);
#if WITH_EDITOR
			// So it previews in the designer like the row
			Point->SetDesignerFlags(GetDesignerFlags());
#endif
			const float Gap = Index > 0 ? PointSpacing : 0.0f;
			UPanelSlot* PointSlot = Points->AddChild(Point);
			if (UHorizontalBoxSlot* RowSlot = Cast<UHorizontalBoxSlot>(PointSlot))
			{
				RowSlot->SetPadding(FMargin(Gap, 0.0f, 0.0f, 0.0f));
				RowSlot->SetVerticalAlignment(VAlign_Center);
			}
			else if (UVerticalBoxSlot* ColumnSlot = Cast<UVerticalBoxSlot>(PointSlot))
			{
				ColumnSlot->SetPadding(FMargin(0.0f, Gap, 0.0f, 0.0f));
				ColumnSlot->SetHorizontalAlignment(HAlign_Center);
			}
		}
	}

	// The next point comes back into the first one not full
	const int32 NextIndex = FMath::FloorToInt(Remaining);
	for (int32 Index = 0; Index < Points->GetChildrenCount(); ++Index)
	{
		UKzGuardPointWidget* Point = Cast<UKzGuardPointWidget>(Points->GetChildAt(Index));
		if (!Point)
		{
			continue;
		}

		if (bBroken)
		{
			Point->ShowPoint(0.0f, EKzGuardPointState::Broken);
			continue;
		}

		float PointFill = FMath::Clamp(Remaining - Index, 0.0f, 1.0f);
		if (Index == NextIndex)
		{
			PointFill = FMath::Max(PointFill, Next);
		}
		const EKzGuardPointState State = PointFill >= 1.0f ? EKzGuardPointState::Full : PointFill > 0.0f ? EKzGuardPointState::Partial : EKzGuardPointState::Empty;
		Point->ShowPoint(PointFill, State);
	}
}