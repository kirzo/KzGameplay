// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameplayTagContainer.h"
#include "Templates/SubclassOf.h"
#include "KzInteractionPromptWidget.generated.h"

class APawn;
class UKzInteractableComponent;
class UKzInteractorComponent;
class UKzTextStyle;
class USoundBase;
class UTextBlock;

UENUM(BlueprintType)
enum class EKzInteractionPromptPlacement : uint8
{
	/** Over the focused interactable. */
	World,
	/** Always at Screen Position. */
	Screen
};

/** How the prompt shows an interactable that cannot be used for one reason, nearby or focused. */
USTRUCT(BlueprintType)
struct KZGAMEPLAYUI_API FKzInteractionPromptReason
{
	GENERATED_BODY()

	/** Focused, it still shows as if only nearby: its nearby text, without keys. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	bool bShowAsHint = false;

	/** Prompt Text's look meanwhile, if it is a KzTextBlock. None keeps the look it would have otherwise. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	TSubclassOf<UKzTextStyle> Look;

	/** Played when the player presses interact on it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	TObjectPtr<USoundBase> PressSound;
};

/**
 * The owning player's interaction prompt: shows the Prompt Text of the interactable their pawn's interactor focuses or, before anything
 * is focused, of the best one nearby, greyed and without keys. Hides while there is neither or an interaction is running. Make it full
 * screen, with Prompt in a Canvas Panel, whose anchors Placement sets, also in the designer. The keys go inside Prompt, as a
 * KzInputKeysWidget, a KzTextBlock with {Input.Interact} or a KzInputIcon with an Input Tag, named Keys. A KzTextBlock Prompt Text
 * takes the looks of its style, Nearby Look while only nearby, and those of Reasons while what it shows cannot be used.
 */
UCLASS(Abstract)
class KZGAMEPLAYUI_API UKzInteractionPromptWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void SetPlacement(EKzInteractionPromptPlacement NewPlacement);

	/** Whether the prompt shows something as only nearby: not focused yet, or focused but unavailable for a reason shown as a hint. */
	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool IsShowingNearby() const { return bShownNearby; }

protected:
	/** Placed by Placement, and collapsed while there is nothing to show. */
	UPROPERTY(BlueprintReadOnly, Category = "Interaction", meta = (BindWidget))
	TObjectPtr<UWidget> Prompt;

	/** Gets the interactable's Prompt Text with its arguments ({Item}...), and is disabled while the interactable cannot be used or is only nearby. */
	UPROPERTY(BlueprintReadOnly, Category = "Interaction", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PromptText;

	/** Collapsed while the prompt shows something only nearby, so what shows is centered on the interactable. */
	UPROPERTY(BlueprintReadOnly, Category = "Interaction", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Keys;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	EKzInteractionPromptPlacement Placement = EKzInteractionPromptPlacement::World;

	/** Where Prompt's alignment point goes, as a fraction of the screen: 0, 0 is the top left corner and 1, 1 the bottom right. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction", meta = (EditCondition = "Placement == EKzInteractionPromptPlacement::Screen"))
	FVector2D ScreenPosition = FVector2D(0.85, 0.85);

	/** Added to the interactable's location, in world space, unless it has its own Prompt Offset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction", meta = (EditCondition = "Placement == EKzInteractionPromptPlacement::World"))
	FVector WorldOffset = FVector::ZeroVector;

	/** Keeps the prompt inside the screen when the interactable is near an edge or off it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction", meta = (EditCondition = "Placement == EKzInteractionPromptPlacement::World"))
	bool bKeepOnScreen = true;

	/** Distance from the screen edges the prompt keeps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction", meta = (EditCondition = "Placement == EKzInteractionPromptPlacement::World && bKeepOnScreen"))
	float EdgeMargin = 50.0f;

	/** Prompt Text's look while only nearby, if it is a KzTextBlock. None keeps its Disabled look. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	TSubclassOf<UKzTextStyle> NearbyLook;

	/** How what cannot be used for these reasons shows. A reason without an entry takes its closest parent's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Interaction")
	TMap<FGameplayTag, FKzInteractionPromptReason> Reasons;

	/** The prompt appears, its text already set. By default Prompt becomes visible: an override that animates it in calls the parent first. */
	UFUNCTION(BlueprintNativeEvent, Category = "Interaction")
	void OnShowPrompt();

	/** The prompt goes away. By default Prompt collapses: an override that animates it out leaves it visible, and it keeps following the interactable meanwhile. */
	UFUNCTION(BlueprintNativeEvent, Category = "Interaction")
	void OnHidePrompt();

	/** The prompt changed: another interactable, none, the same one getting focused, or becoming usable or not, with why not. Nearby only, it is not available, and Reason says why it would not be up close. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Interaction")
	void OnPromptChanged(UKzInteractableComponent* Interactable, bool bAvailable, FGameplayTag Reason);

	/** The player pressed interact on something that cannot be used, after its reason's Press Sound. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Interaction")
	void OnBlockedPress(UKzInteractableComponent* Interactable, FGameplayTag Reason);

	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** Anchors Prompt at the screen center, where World placement moves it from, or at Screen Position. */
	void ApplyPlacement();

	/** The entry of Reason, or of its closest parent with one. */
	const FKzInteractionPromptReason* FindReason(FGameplayTag Reason) const;

	/** Listens to the interactor of Pawn, and no longer to the last one. */
	void BindInteractor(APawn* Pawn);

	UFUNCTION()
	void HandleInteractBlocked(UKzInteractableComponent* Interactable, FGameplayTag Reason);

	TWeakObjectPtr<APawn> InteractorPawn;
	TWeakObjectPtr<UKzInteractorComponent> Interactor;

	/** The interactable the prompt shows, focused or nearby, if any. */
	TWeakObjectPtr<UKzInteractableComponent> Shown;

	/** The last interactable shown, which Prompt follows while visible, also while it animates out. */
	TWeakObjectPtr<UKzInteractableComponent> Anchor;

	/** Kept apart from Shown: an interactable destroyed while shown still has to hide the prompt. */
	bool bPromptShown = false;
	bool bShownAvailable = true;
	bool bShownNearby = false;
	FGameplayTag ShownReason;

	/** What Keys is when shown, as laid out. */
	ESlateVisibility KeysVisibility = ESlateVisibility::Visible;

	/** The shown interactable's Prompt Text as last formatted, to format it again only when it changes. */
	FText ShownPromptText;
};
