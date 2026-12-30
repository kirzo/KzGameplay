// Copyright 2026 kirzo

#pragma once

#include "CoreMinimal.h"
#include "Framework/Commands/UIAction.h"

struct FToolMenuSection;

namespace KzGraphPicker
{
	/** Adds the three dots that go after a graph's button in the toolbar: they pick the game's graph, the property Graph of Settings, and save it to the project config. */
	void AddToToolbar(FToolMenuSection& Section, FName Name, UObject& Settings, const FText& GraphName, bool bAllowClear, FIsActionButtonVisible IsVisible = FIsActionButtonVisible());
}