// Copyright 2026 kirzo

#include "Factories/DefenseGraphAssetFactory.h"
#include "Combat/KzDefenseGraph.h"

UDefenseGraphAssetFactory::UDefenseGraphAssetFactory()
{
	SupportedClass = UKzDefenseGraph::StaticClass();
}