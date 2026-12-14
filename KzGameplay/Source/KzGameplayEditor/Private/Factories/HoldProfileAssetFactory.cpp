// Copyright 2026 kirzo

#include "Factories/HoldProfileAssetFactory.h"
#include "Interaction/KzHoldProfile.h"

UHoldProfileAssetFactory::UHoldProfileAssetFactory()
{
	bCreateNew = true;
	bEditAfterNew = true;
	SupportedClass = UKzHoldProfile::StaticClass();
}

UObject* UHoldProfileAssetFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	return NewObject<UKzHoldProfile>(InParent, Class, Name, Flags | RF_Transactional);
}