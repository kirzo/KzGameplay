// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "KzCameraProfile.generated.h"

class UKzCameraModule;

/**
 * A camera preset: modules that a camera rig, or a layer brought by a volume, a marker or Blueprint, takes under its own.
 * A module of their own replaces the profile's of its kind; the profile's other kinds apply as they are.
 */
UCLASS(BlueprintType)
class KZGAMEPLAY_API UKzCameraProfile : public UDataAsset
{
	GENERATED_BODY()

public:
	/** One per kind; if a kind repeats, the first counts. */
	UPROPERTY(EditAnywhere, Instanced, BlueprintReadOnly, Category = "Camera")
	TArray<TObjectPtr<UKzCameraModule>> Modules;
};