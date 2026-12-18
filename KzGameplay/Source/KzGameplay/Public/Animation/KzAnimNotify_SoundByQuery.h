// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "Core/KzDatabase.h"
#include "GameplayTagContainer.h"
#include "KzAnimNotify_SoundByQuery.generated.h"

/**
 * Plays the sound a query picks, such as the swing of whatever the hand holds: from the Database fragment of the item in Slot, or from the owner's
 * database when it has a more specific one. Works in any animation, played by anything.
 */
UCLASS(meta = (DisplayName = "Sound (By Query)"))
class KZGAMEPLAY_API UKzAnimNotify_SoundByQuery : public UAnimNotify
{
	GENERATED_BODY()

public:
	UKzAnimNotify_SoundByQuery();

	/** The slot whose item answers; with nothing in it, only the owner's database does. */
	UPROPERTY(EditAnywhere, Category = "Sound", meta = (Categories = "Equipment.Slot"))
	FGameplayTag Slot;

	/** What to ask, from tables of soft sound references. The item's ItemTags and the owner's state are the context. */
	UPROPERTY(EditAnywhere, Category = "Sound")
	FKzDatabaseQuery Query;

	UPROPERTY(EditAnywhere, Category = "Sound", meta = (ClampMin = "0"))
	float VolumeMultiplier = 1.0f;

	virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
	virtual FString GetNotifyName_Implementation() const override;
};