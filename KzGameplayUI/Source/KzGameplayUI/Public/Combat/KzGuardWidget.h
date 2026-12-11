// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "KzGuardWidget.generated.h"

class APawn;
class UPanelWidget;
class UProgressBar;

/** How a point of the guard stands. */
UENUM(BlueprintType)
enum class EKzGuardPointState : uint8
{
	Full,

	/** Partly there: coming back, or worn by part of a point. */
	Partial,

	Empty,

	/** The whole guard is broken. */
	Broken
};

/** One point of the guard in a Kz Guard Widget. Fill follows how full it is, and Broken shows only while the guard is broken. */
UCLASS(Abstract)
class KZGAMEPLAYUI_API UKzGuardPointWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Shows the point, from 0 to 1 full. By default, Fill's percent and colour and Broken's visibility. */
	UFUNCTION(BlueprintNativeEvent, Category = "Guard")
	void ShowPoint(float InFill, EKzGuardPointState State);

protected:
	UPROPERTY(BlueprintReadOnly, Category = "Guard", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> Fill;

	UPROPERTY(BlueprintReadOnly, Category = "Guard", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> Broken;

	/** Fill's colour on a full point. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard")
	FLinearColor FullColor = FLinearColor::White;

	/** Fill's colour on a partial one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard")
	FLinearColor PartialColor = FLinearColor(1.0f, 1.0f, 1.0f, 0.5f);
};

/**
 * The owning player's guard, as the Block ability keeps it against the Defense item their pawn holds: a Point Class widget per point in Points, full
 * to what is left, the next one filling while it comes back, and Broken Bar filling over Broken Time once it breaks. Follows the player to every pawn
 * they possess, and collapses Points while the pawn holds nothing whose guard wears.
 */
UCLASS(Abstract)
class KZGAMEPLAYUI_API UKzGuardWidget : public UUserWidget
{
	GENERATED_BODY()

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard")
	TSubclassOf<UKzGuardPointWidget> PointClass;

	/** Space between points, in a horizontal or vertical box. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guard", meta = (ClampMin = "0"))
	float PointSpacing = 4.0f;

#if WITH_EDITORONLY_DATA
	/** Shown in the designer, where there is no pawn to read the guard from. */
	UPROPERTY(EditAnywhere, Category = "Guard|Preview", meta = (ClampMin = "0"))
	int32 PreviewPoints = 3;

	UPROPERTY(EditAnywhere, Category = "Guard|Preview", meta = (ClampMin = "0"))
	float PreviewRemaining = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Guard|Preview", meta = (ClampMin = "0", ClampMax = "1"))
	float PreviewNext = 0.6f;

	UPROPERTY(EditAnywhere, Category = "Guard|Preview")
	bool bPreviewBroken = false;
#endif

	/** Filled with the points, replacing whatever it holds in the designer. */
	UPROPERTY(BlueprintReadOnly, Category = "Guard", meta = (BindWidget))
	TObjectPtr<UPanelWidget> Points;

	/** Filled over Broken Time while the guard is broken, and collapsed otherwise. */
	UPROPERTY(BlueprintReadOnly, Category = "Guard", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> BrokenBar;

	/** A blocked hit took some of the guard. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Guard")
	void OnGuardHit();

	UFUNCTION(BlueprintImplementableEvent, Category = "Guard")
	void OnGuardBroken();

	/** Broken Time is over and the guard is whole again. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Guard")
	void OnGuardRestored();

	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** Reads the pawn's guard, shows it and tells what changed. */
	void Refresh();

	void Show(int32 Count, float Remaining, float Next, bool bBroken, float BrokenProgress);

	TWeakObjectPtr<const APawn> LastPawn;
	int32 LastPoints = 0;
	float LastRemaining = 0.0f;
	bool bLastBroken = false;
};