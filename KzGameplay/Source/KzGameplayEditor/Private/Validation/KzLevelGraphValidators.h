// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Validation/KzAssetValidator.h"
#include "KzLevelGraphValidators.generated.h"

/** Reports what keeps the levels of a Level Graph from being played: maps, gates that aren't placed or don't meet, and levels nobody can get to. */
UCLASS()
class UKzLevelGraphValidator : public UKzAssetValidator
{
	GENERATED_BODY()

public:
	virtual bool CanValidate_Implementation(const UObject* Asset) const override;
	virtual void Validate_Implementation(const UObject* Asset, TArray<FKzValidationIssue>& OutIssues) const override;

	/** It is unfinished for most of its life: its editor's Validate is where to ask. */
	virtual bool RunsOnSave() const override { return false; }
};