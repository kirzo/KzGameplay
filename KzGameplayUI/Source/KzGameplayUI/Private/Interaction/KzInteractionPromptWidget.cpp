// Copyright 2026 kirzo

#include "Interaction/KzInteractionPromptWidget.h"
#include "Interaction/KzInteractableComponent.h"
#include "Interaction/KzInteractorComponent.h"
#include "Kismet/KzSystemLibrary.h"
#include "KzTextBlock.h"
#include "KzTextStyle.h"
#include "KzUIFunctionLibrary.h"

#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

void UKzInteractionPromptWidget::SetPlacement(EKzInteractionPromptPlacement NewPlacement)
{
	Placement = NewPlacement;
	ApplyPlacement();
}

void UKzInteractionPromptWidget::ApplyPlacement()
{
	if (UCanvasPanelSlot* PromptSlot = Cast<UCanvasPanelSlot>(Prompt->Slot))
	{
		const FVector2D Point = Placement == EKzInteractionPromptPlacement::Screen ? ScreenPosition : FVector2D(0.5);
		PromptSlot->SetAnchors(FAnchors(static_cast<float>(Point.X), static_cast<float>(Point.Y)));
	}
	Prompt->SetRenderTranslation(FVector2D::ZeroVector);
}

const FKzInteractionPromptReason* UKzInteractionPromptWidget::FindReason(FGameplayTag Reason) const
{
	for (FGameplayTag Tag = Reason; Tag.IsValid(); Tag = Tag.RequestDirectParent())
	{
		if (const FKzInteractionPromptReason* Entry = Reasons.Find(Tag))
		{
			return Entry;
		}
	}
	return nullptr;
}

void UKzInteractionPromptWidget::BindInteractor(APawn* Pawn)
{
	if (UKzInteractorComponent* Old = Interactor.Get())
	{
		Old->OnInteractBlocked.RemoveDynamic(this, &UKzInteractionPromptWidget::HandleInteractBlocked);
	}

	InteractorPawn = Pawn;
	Interactor = UKzSystemLibrary::FindComponentInActorOrController<UKzInteractorComponent>(Pawn);

	if (UKzInteractorComponent* New = Interactor.Get())
	{
		New->OnInteractBlocked.AddUniqueDynamic(this, &UKzInteractionPromptWidget::HandleInteractBlocked);
	}
}

void UKzInteractionPromptWidget::HandleInteractBlocked(UKzInteractableComponent* Interactable, FGameplayTag Reason)
{
	const FKzInteractionPromptReason* Entry = FindReason(Reason);
	if (Entry && Entry->PressSound)
	{
		UGameplayStatics::PlaySound2D(this, Entry->PressSound);
	}
	OnBlockedPress(Interactable, Reason);
}

void UKzInteractionPromptWidget::NativePreConstruct()
{
	Super::NativePreConstruct();

	// Also in the designer, to see where a Screen prompt goes
	ApplyPlacement();
}

void UKzInteractionPromptWidget::NativeConstruct()
{
	Super::NativeConstruct();

	Shown = nullptr;
	Anchor = nullptr;
	bPromptShown = false;
	bShownAvailable = true;
	bShownNearby = false;
	ShownReason = FGameplayTag();
	KeysVisibility = Keys ? Keys->GetVisibility() : ESlateVisibility::Visible;
	Prompt->SetVisibility(ESlateVisibility::Collapsed);
}

void UKzInteractionPromptWidget::NativeDestruct()
{
	// Constructed again, it looks the interactor up again
	BindInteractor(nullptr);

	Super::NativeDestruct();
}

void UKzInteractionPromptWidget::OnShowPrompt_Implementation()
{
	Prompt->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UKzInteractionPromptWidget::OnHidePrompt_Implementation()
{
	Prompt->SetVisibility(ESlateVisibility::Collapsed);
}

void UKzInteractionPromptWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// The interactor is looked up again only when the pawn changes: possession, respawn
	APawn* Pawn = GetOwningPlayerPawn();
	if (Pawn != InteractorPawn.Get())
	{
		BindInteractor(Pawn);
	}

	UKzInteractorComponent* InteractorComponent = Interactor.Get();
	const bool bFree = InteractorComponent && !InteractorComponent->IsInteractingContinuously();
	UKzInteractableComponent* Focus = bFree ? InteractorComponent->GetCurrentFocus() : nullptr;

	// Before anything can be used, what is near enough to notice
	UKzInteractableComponent* Target = Focus ? Focus : (bFree ? InteractorComponent->GetNearbyFocus() : nullptr);
	FGameplayTag Reason = Focus ? InteractorComponent->GetFocusUnavailableReason() : (Target ? InteractorComponent->GetNearbyFocusUnavailableReason() : FGameplayTag());
	const FKzInteractionPromptReason* ReasonEntry = FindReason(Reason);

	// Focused but unavailable for a reason shown as a hint, it shows what it shows nearby, which may be nothing
	const bool bHint = Focus && !InteractorComponent->IsFocusAvailable() && ReasonEntry && ReasonEntry->bShowAsHint;
	if (bHint && !Focus->ShowsNearbyPrompt())
	{
		Target = nullptr;
		Reason = FGameplayTag();
		ReasonEntry = nullptr;
	}

	const bool bNearby = Target && (!Focus || bHint);
	const bool bShow = Target != nullptr;
	const bool bAvailable = !Target || (!bNearby && InteractorComponent->IsFocusAvailable());
	const bool bFocusChanged = Target != Shown.Get() || bShow != bPromptShown || bNearby != bShownNearby;

	// On every new target, even if empty, and when its text changes; formatting with the arguments only then, not every frame
	const FText* SourceText = Target ? (bNearby ? &Target->GetNearbyPromptSource() : &Target->PromptText) : nullptr;
	if (SourceText && PromptText && (bFocusChanged || !ShownPromptText.IdenticalTo(*SourceText)))
	{
		ShownPromptText = *SourceText;
		PromptText->SetText(bNearby ? Target->GetNearbyPromptText(InteractorComponent) : Target->GetPromptText(InteractorComponent));
	}

	if (bFocusChanged || bAvailable != bShownAvailable || Reason != ShownReason)
	{
		Shown = Target;
		bShownAvailable = bAvailable;
		bShownNearby = bNearby;
		ShownReason = Reason;
		if (Target)
		{
			Anchor = Target;
		}
		if (PromptText)
		{
			PromptText->SetIsEnabled(bAvailable);
		}
		// Kept while hiding, so an animated hide goes out with the look it had
		UKzTextBlock* KzPromptText = Cast<UKzTextBlock>(PromptText);
		if (KzPromptText && Target)
		{
			TSubclassOf<UKzTextStyle> Look;
			if (ReasonEntry)
			{
				Look = ReasonEntry->Look;
			}
			if (!Look && bNearby)
			{
				Look = NearbyLook;
			}
			KzPromptText->SetLookOverride(Look);
		}
		if (Keys)
		{
			Keys->SetVisibility(bNearby ? ESlateVisibility::Collapsed : KeysVisibility);
		}

		if (bShow != bPromptShown)
		{
			bPromptShown = bShow;
			if (bShow)
			{
				OnShowPrompt();
			}
			else
			{
				OnHidePrompt();
			}
		}
		OnPromptChanged(Target, bAvailable, Reason);

		// This tick runs mid-paint: unmeasured, Prompt would be laid out this frame with the size of its last content, or none
		const TSharedPtr<SWidget> PromptWidget = Prompt->GetCachedWidget();
		if (bShow && PromptWidget)
		{
			PromptWidget->MarkPrepassAsDirty();
			PromptWidget->SlatePrepass(MyGeometry.Scale);
		}
	}

	FVector2D Position;
	const UKzInteractableComponent* AnchorComponent = Anchor.Get();
	if (Placement == EKzInteractionPromptPlacement::World && AnchorComponent && Prompt->IsVisible())
	{
		const FVector Location = AnchorComponent->bOverridePromptOffset
			? AnchorComponent->GetComponentTransform().TransformPosition(AnchorComponent->PromptOffset)
			: AnchorComponent->GetComponentLocation() + WorldOffset;
		if (UKzUIFunctionLibrary::ProjectWorldLocationToViewport(this, Location, Position, bKeepOnScreen, EdgeMargin))
		{
			Prompt->SetRenderTranslation(Position);
		}
	}
}
