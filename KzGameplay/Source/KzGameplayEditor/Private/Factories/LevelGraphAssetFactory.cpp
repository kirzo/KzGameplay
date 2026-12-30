// Copyright 2026 kirzo

#include "Factories/LevelGraphAssetFactory.h"
#include "Levels/KzLevelGraph.h"

ULevelGraphAssetFactory::ULevelGraphAssetFactory()
{
	bCreateNew = true;
	bEditAfterNew = true;
	SupportedClass = UKzLevelGraph::StaticClass();
}

UObject* ULevelGraphAssetFactory::FactoryCreateNew(UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	return NewObject<UKzLevelGraph>(InParent, Class, Name, Flags | RF_Transactional);
}