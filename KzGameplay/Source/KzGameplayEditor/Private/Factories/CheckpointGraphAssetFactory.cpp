// Copyright 2026 kirzo

#include "Factories/CheckpointGraphAssetFactory.h"
#include "Checkpoint/KzCheckpointGraph.h"

UCheckpointGraphAssetFactory::UCheckpointGraphAssetFactory()
{
	SupportedClass = UKzCheckpointGraph::StaticClass();
}