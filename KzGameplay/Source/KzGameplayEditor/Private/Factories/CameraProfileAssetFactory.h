// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "CameraProfileAssetFactory.generated.h"

UCLASS()
class UCameraProfileAssetFactory : public UFactory
{
	GENERATED_BODY()

public:
	UCameraProfileAssetFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};