// Copyright 2026 kirzo

#include "Collision/KzSurfaceSettings.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

FGameplayTag UKzSurfaceSettings::GetTag(const UPhysicalMaterial* PhysicalMaterial)
{
	const FGameplayTag* Tag = PhysicalMaterial ? Get()->SurfaceTags.Find(PhysicalMaterial->SurfaceType) : nullptr;
	return Tag ? *Tag : FGameplayTag();
}