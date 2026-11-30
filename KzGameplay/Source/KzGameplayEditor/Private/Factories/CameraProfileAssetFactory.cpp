// Copyright 2026 kirzo

#include "Factories/CameraProfileAssetFactory.h"
#include "Camera/KzCameraProfile.h"

UCameraProfileAssetFactory::UCameraProfileAssetFactory()
{
	bCreateNew = true;
	bEditAfterNew = true;
	SupportedClass = UKzCameraProfile::StaticClass();
}

UObject* UCameraProfileAssetFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	return NewObject<UKzCameraProfile>(InParent, Class, Name, Flags | RF_Transactional);
}