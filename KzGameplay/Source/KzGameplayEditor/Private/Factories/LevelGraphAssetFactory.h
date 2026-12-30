// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "LevelGraphAssetFactory.generated.h"

UCLASS()
class ULevelGraphAssetFactory : public UFactory
{
	GENERATED_BODY()

public:
	ULevelGraphAssetFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};