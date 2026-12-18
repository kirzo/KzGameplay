// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Chaos/ChaosEngineInterface.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "KzSurfaceSettings.generated.h"

class UPhysicalMaterial;

/** Physical surface settings, under Project Settings -> Plugins -> Kz Surfaces. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Kz Surfaces"))
class KZGAMEPLAY_API UKzSurfaceSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const UKzSurfaceSettings* Get() { return GetDefault<UKzSurfaceSettings>(); }

	/** The tag of the physical material's surface, or none. */
	static FGameplayTag GetTag(const UPhysicalMaterial* PhysicalMaterial);

	/** The tag each physical surface stands for, such as Surface.Wood for Wood: what was hit, as context for Kz Burst sounds picked by query. */
	UPROPERTY(Config, EditAnywhere, Category = "Surfaces", meta = (Categories = "Surface", ForceInlineRow))
	TMap<TEnumAsByte<EPhysicalSurface>, FGameplayTag> SurfaceTags;
};