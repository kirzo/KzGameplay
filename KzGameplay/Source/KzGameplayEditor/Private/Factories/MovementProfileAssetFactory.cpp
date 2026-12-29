// Copyright 2026 kirzo

#include "Factories/MovementProfileAssetFactory.h"
#include "Characters/KzMovementProfile.h"

UMovementProfileAssetFactory::UMovementProfileAssetFactory()
{
	bCreateNew = true;
	bEditAfterNew = true;
	SupportedClass = UKzMovementProfile::StaticClass();
}

UObject* UMovementProfileAssetFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	return NewObject<UKzMovementProfile>(InParent, Class, Name, Flags | RF_Transactional);
}