// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Factories/Factory.h"
#include "HoldProfileAssetFactory.generated.h"

UCLASS()
class UHoldProfileAssetFactory : public UFactory
{
	GENERATED_BODY()

public:
	UHoldProfileAssetFactory();

	virtual UObject* FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn) override;
};