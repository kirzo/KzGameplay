// Copyright 2026 kirzo

#include "KzGameplay.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "GameplayDebugger.h"
#include "Camera/KzCameraDebuggerCategory.h"
#include "Characters/KzLookAtDebuggerCategory.h"
#include "Combat/KzCombatDebuggerCategory.h"
#include "Combat/KzTargetingDebuggerCategory.h"
#include "Facts/KzFactsDebuggerCategory.h"
#include "Input/KzInputDebuggerCategory.h"
#include "Interaction/Debugger/KzGameplayDebuggerCategory.h"
#include "Save/KzSaveDebuggerCategory.h"
#endif

#define LOCTEXT_NAMESPACE "FKzGameplayModule"

void FKzGameplayModule::StartupModule()
{
#if WITH_GAMEPLAY_DEBUGGER
	IGameplayDebugger& GameplayDebuggerModule = IGameplayDebugger::Get();

	GameplayDebuggerModule.RegisterCategory("KzInteraction", IGameplayDebugger::FOnGetCategory::CreateStatic(&FKzGameplayDebuggerCategory::MakeInstance), EGameplayDebuggerCategoryState::EnabledInGameAndSimulate);
	GameplayDebuggerModule.RegisterCategory("KzTargeting", IGameplayDebugger::FOnGetCategory::CreateStatic(&FKzTargetingDebuggerCategory::MakeInstance), EGameplayDebuggerCategoryState::EnabledInGameAndSimulate);
	GameplayDebuggerModule.RegisterCategory("KzCombat", IGameplayDebugger::FOnGetCategory::CreateStatic(&FKzCombatDebuggerCategory::MakeInstance), EGameplayDebuggerCategoryState::EnabledInGameAndSimulate);
	GameplayDebuggerModule.RegisterCategory("KzCamera", IGameplayDebugger::FOnGetCategory::CreateStatic(&FKzCameraDebuggerCategory::MakeInstance), EGameplayDebuggerCategoryState::Disabled);
	GameplayDebuggerModule.RegisterCategory("KzSave", IGameplayDebugger::FOnGetCategory::CreateStatic(&FKzSaveDebuggerCategory::MakeInstance), EGameplayDebuggerCategoryState::Disabled);
	GameplayDebuggerModule.RegisterCategory("KzFacts", IGameplayDebugger::FOnGetCategory::CreateStatic(&FKzFactsDebuggerCategory::MakeInstance), EGameplayDebuggerCategoryState::Disabled);
	GameplayDebuggerModule.RegisterCategory("KzInput", IGameplayDebugger::FOnGetCategory::CreateStatic(&FKzInputDebuggerCategory::MakeInstance), EGameplayDebuggerCategoryState::Disabled);
	GameplayDebuggerModule.RegisterCategory("KzLookAt", IGameplayDebugger::FOnGetCategory::CreateStatic(&FKzLookAtDebuggerCategory::MakeInstance), EGameplayDebuggerCategoryState::Disabled);
	GameplayDebuggerModule.NotifyCategoriesChanged();
#endif
}

void FKzGameplayModule::ShutdownModule()
{
#if WITH_GAMEPLAY_DEBUGGER
	if (IGameplayDebugger::IsAvailable())
	{
		IGameplayDebugger::Get().UnregisterCategory("KzInteraction");
		IGameplayDebugger::Get().UnregisterCategory("KzTargeting");
		IGameplayDebugger::Get().UnregisterCategory("KzCombat");
		IGameplayDebugger::Get().UnregisterCategory("KzCamera");
		IGameplayDebugger::Get().UnregisterCategory("KzSave");
		IGameplayDebugger::Get().UnregisterCategory("KzFacts");
		IGameplayDebugger::Get().UnregisterCategory("KzInput");
		IGameplayDebugger::Get().UnregisterCategory("KzLookAt");
		IGameplayDebugger::Get().NotifyCategoriesChanged();
	}
#endif
}

#undef LOCTEXT_NAMESPACE
	
IMPLEMENT_MODULE(FKzGameplayModule, KzGameplay)