// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "ScriptableTasks/ScriptableAction.h"
#include "KzHoldProfile.generated.h"

/** How an avatar holds one style of transportable: where the object sits against it while lifted, and the pose it takes. */
USTRUCT(BlueprintType)
struct KZGAMEPLAY_API FKzHoldPose
{
	GENERATED_BODY()

	/** Declares the context of Pose: a map value has no owning constructor to do it for it. */
	FKzHoldPose();

	/** From the avatar's centre to its hands: how far in front of it an object grabbed with no interaction spot comes to rest when it lifts it alone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hold", meta = (ClampMin = 0.0, Units = "Centimeters"))
	float Reach = 45.0f;

	/** How high its hands carry the object, above its feet or, when it carries the object alone, above Socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hold", meta = (Units = "Centimeters"))
	float Height = 80.0f;

	/** Bone or socket of the avatar's mesh its hands ride on while it carries the object alone, so the object moves with its body. None: its feet. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hold")
	FName Socket;

	/** Runs while it holds the object, for the hands to reach for it. Same context as the transportable's HoldAction: Owner, Self, Holder and Interactable. */
	UPROPERTY(EditAnywhere, Category = "Hold")
	FScriptableAction Pose;
};

/**
 * How an avatar holds what it carries (UKzTransportableComponent), style by style. A transportable names how it is held with its HoldStyle and
 * the profile of whoever grabs it answers with a pose, so each avatar carries the same object at its own reach and height, in its own pose.
 */
UCLASS(BlueprintType)
class KZGAMEPLAY_API UKzHoldProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** For a style missing from Styles, and for objects that name none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hold")
	FKzHoldPose Default;

	/** Pose for each HoldStyle a transportable may name. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hold")
	TMap<FGameplayTag, FKzHoldPose> Styles;

	/** The pose for Style, or Default. */
	const FKzHoldPose& GetPose(FGameplayTag Style) const;
};