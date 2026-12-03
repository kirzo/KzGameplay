// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KzSaveIndicatorWidget.generated.h"

/**
 * Shows while the game saves, from when a save starts until every save is written, and at least Min Visible Time, which some
 * platforms ask for. Indicator is collapsed meanwhile; how it looks is the game's, and On Show Indicator and On Hide Indicator can
 * animate it.
 */
UCLASS(Abstract)
class KZGAMEPLAYUI_API UKzSaveIndicatorWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	/** Visible while saving. */
	UPROPERTY(BlueprintReadOnly, Category = "Save", meta = (BindWidget))
	TObjectPtr<UWidget> Indicator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Save", meta = (ClampMin = "0", Units = "Seconds"))
	float MinVisibleTime = 1.0f;

	/** By default Indicator becomes visible: an override that animates it in calls the parent first. */
	UFUNCTION(BlueprintNativeEvent, Category = "Save")
	void OnShowIndicator();

	/** By default Indicator collapses: an override that animates it out collapses it at the end. */
	UFUNCTION(BlueprintNativeEvent, Category = "Save")
	void OnHideIndicator();

	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

private:
	bool bShown = false;
	double ShowTime = 0.0;
	FTimerHandle HideTimer;

	UFUNCTION()
	void HandleSaveStarted(const FString& SavedSlot);

	UFUNCTION()
	void HandleSaveFinished(const FString& SavedSlot, bool bSuccess);

	void TryHide();
};