// Copyright 2026 kirzo

#pragma once

#include "KzGameplayEditor.h"
#include "KzGameplayEditorStyle.h"
#include "Customizations/KzItemFragmentRowCustomizer.h"
#include "Customizations/KzInputProfileRowCustomizer.h"
#include "Customizations/KzCapabilitySetRowCustomizer.h"
#include "Customizations/KzFactionSettingsCustomization.h"
#include "Customizations/KzHitDirectionCustomization.h"
#include "Customizations/KzAnimTimeCustomization.h"
#include "Customizations/KzTimeStopsCustomization.h"
#include "Customizations/KzLightingRigCustomization.h"
#include "Customizations/KzAnimPropertyMappingCustomization.h"
#include "Customizations/KzGameplayTagPropertyMappingCustomization.h"
#include "Customizations/KzCheckpointNodeRefCustomization.h"
#include "Checkpoint/KzCheckpointEditor.h"
#include "Checkpoint/KzCheckpointGraph.h"
#include "Customizations/KzLevelGateRefCustomization.h"
#include "Levels/KzLevelEditor.h"
#include "Levels/KzLevelGraph.h"
#include "Levels/KzLevelGraphEditor.h"
#include "Sequencer/KzLightingTrackEditor.h"
#include "ISequencerModule.h"
#include "Animation/KzAnimationNotifyState.h"
#include "Combat/KzCombatTypes.h"

#include "Items/KzItemDefinition.h"
#include "Equipment/KzEquipmentLayout.h"
#include "Input/KzInputProfile.h"
#include "Capabilities/KzCapabilitySet.h"
#include "Animation/KzAnimationPreview.h"
#include "Animation/KzAnimationSource.h"
#include "Animation/KzAnimInstance.h"
#include "Combat/KzComboEditor.h"
#include "Combat/KzComboNodeBodies.h"
#include "Combat/KzComboGraph.h"
#include "Combat/KzDefenseGraph.h"
#include "Combat/KzCombatConfig.h"
#include "Combat/KzAttackSet.h"
#include "Combat/KzTimeStop.h"
#include "Combat/KzReactionDirections.h"
#include "Factions/KzFactionSettings.h"
#include "Camera/KzCameraProfile.h"
#include "Characters/KzMovementProfile.h"
#include "Interaction/KzHoldProfile.h"
#include "KzLightingProfile.h"
#include "KzLightingRig.h"
#include "Engagement/KzEngagementComponent.h"
#include "Engagement/KzEngagementVisualizer.h"
#include "Spawning/KzSpawnComponent.h"
#include "Spawning/KzSpawnVisualizer.h"
#include "Encounter/KzEncounterComponent.h"
#include "Encounter/KzEncounterVisualizer.h"
#include "Factories/ItemDefinitionActorFactory.h"

#include "Editor.h"
#include "Subsystems/PlacementSubsystem.h"

#include "Editors/KzArrayAssetEditor.h"
#include "KzGraphEditor.h"
#include "Widgets/SKzPropertyStack.h"
#include "UObject/StructOnScope.h"
#include "GameplayTagContainer.h"

#define LOCTEXT_NAMESPACE "FKzGameplayEditorModule"

static const FName GameplayTagPropertyMappingName(TEXT("GameplayTagBlueprintPropertyMapping"));

/** Builds read-only rows for an equipment layout's inherited slots, walking the parent chain. */
static TArray<TSharedPtr<FKzStackRow>> BuildEquipmentLayoutInheritedRows(UObject* Asset)
{
	TArray<TSharedPtr<FKzStackRow>> Rows;
	const UKzEquipmentLayout* Layout = Cast<UKzEquipmentLayout>(Asset);
	if (!Layout) { return Rows; }

	// SlotIDs already defined by this layout (or a nearer ancestor as we descend) are overrides.
	TSet<FGameplayTag> DefinedIds;
	for (const FKzEquipmentSlotDefinition& Slot : Layout->Slots)
	{
		DefinedIds.Add(Slot.SlotID);
	}

	const UScriptStruct* SlotStruct = FKzEquipmentSlotDefinition::StaticStruct();

	// Walk ancestors, nearest first, guarding against a broken runtime cycle.
	TSet<const UKzEquipmentLayout*> Visited;
	const UKzEquipmentLayout* Ancestor = Layout->ParentLayout;
	while (Ancestor && !Visited.Contains(Ancestor))
	{
		Visited.Add(Ancestor);

		const FText Group = FText::Format(LOCTEXT("InheritedFrom", "Inherited from {0}"), FText::FromString(Ancestor->GetName()));
		const FText SourceTag = FText::FromString(Ancestor->GetName());

		for (const FKzEquipmentSlotDefinition& Slot : Ancestor->Slots)
		{
			TSharedPtr<FKzStackRow> Row = MakeShared<FKzStackRow>();
			Row->bEditable = false;
			Row->GroupName = Group;
			Row->SourceTag = SourceTag;
			Row->bIsOverridden = DefinedIds.Contains(Slot.SlotID);
			Row->DisplayLabel = Slot.DisplayName.IsEmpty() ? FText::FromString(Slot.SlotID.ToString()) : Slot.DisplayName;

			TSharedPtr<FStructOnScope> Snapshot = MakeShared<FStructOnScope>(SlotStruct);
			SlotStruct->CopyScriptStruct(Snapshot->GetStructMemory(), &Slot);
			Row->Snapshot = Snapshot;

			Rows.Add(Row);

			// Deeper ancestors defining the same slot are overridden by this one.
			DefinedIds.Add(Slot.SlotID);
		}

		Ancestor = Ancestor->ParentLayout;
	}

	return Rows;
}

/** Builds read-only rows for a capability set's inherited capabilities, walking the parent chain. */
static TArray<TSharedPtr<FKzStackRow>> BuildCapabilitySetInheritedRows(UObject* Asset)
{
	TArray<TSharedPtr<FKzStackRow>> Rows;
	const UKzCapabilitySet* Set = Cast<UKzCapabilitySet>(Asset);
	if (!Set) { return Rows; }

	// Capabilities already defined by this set (or a nearer ancestor as we climb) are overrides.
	TSet<FGameplayTag> Defined;
	for (const TPair<FGameplayTag, FKzCapabilityGrant>& Pair : Set->Capabilities)
	{
		Defined.Add(Pair.Key);
	}

	const UScriptStruct* GrantStruct = FKzCapabilityGrant::StaticStruct();

	// Walk ancestors, nearest first, guarding against a chain that loops.
	TSet<const UKzCapabilitySet*> Visited = { Set };
	for (const UKzCapabilitySet* Ancestor = Set->ParentSet; Ancestor && !Visited.Contains(Ancestor); Ancestor = Ancestor->ParentSet)
	{
		Visited.Add(Ancestor);

		const FText SourceTag = FText::FromString(Ancestor->GetName());
		const FText Group = FText::Format(LOCTEXT("InheritedFrom", "Inherited from {0}"), SourceTag);

		for (const TPair<FGameplayTag, FKzCapabilityGrant>& Pair : Ancestor->Capabilities)
		{
			TSharedPtr<FKzStackRow> Row = MakeShared<FKzStackRow>();
			Row->bEditable = false;
			Row->GroupName = Group;
			Row->SourceTag = SourceTag;
			Row->bIsOverridden = Defined.Contains(Pair.Key);
			Row->DisplayLabel = FText::FromString(Pair.Key.ToString());

			TSharedPtr<FStructOnScope> Snapshot = MakeShared<FStructOnScope>(GrantStruct);
			GrantStruct->CopyScriptStruct(Snapshot->GetStructMemory(), &Pair.Value);
			Row->Snapshot = Snapshot;

			Rows.Add(Row);

			// Deeper ancestors defining the same capability are overridden by this one.
			Defined.Add(Pair.Key);
		}
	}

	return Rows;
}

void FKzGameplayEditorModule::OnStartupModule()
{
	FKzGameplayEditorStyle::Initialize();

	TArray<FKzArrayEditorTabConfig> ItemTabs;
	ItemTabs.Add(FKzArrayEditorTabConfig(
		GET_MEMBER_NAME_CHECKED(UKzItemDefinition, Fragments),
		INVTEXT("Fragment"),
		MakeShared<FKzItemFragmentRowCustomizer>()));

	TArray<FKzArrayEditorTabConfig> InputTabs;
	InputTabs.Add(FKzArrayEditorTabConfig(
		GET_MEMBER_NAME_CHECKED(UKzInputProfile, InputActions),
		INVTEXT("Action"),
		MakeShared<FKzInputProfileRowCustomizer>()));

	TArray<FKzArrayEditorTabConfig> LayoutTabs;
	{
		FKzArrayEditorTabConfig SlotsTab(GET_MEMBER_NAME_CHECKED(UKzEquipmentLayout, Slots), INVTEXT("Slot"));
		SlotsTab.ImmutableRowsSource = &BuildEquipmentLayoutInheritedRows;
		LayoutTabs.Add(SlotsTab);
	}

	RegisterAssetTypeAction<UKzItemDefinition, FKzArrayAssetEditor>(KzAssetCategoryBit, INVTEXT("Item"), FColor::FromHex("#F4A261"), { INVTEXT("Gameplay") }, ItemTabs);
	RegisterAssetTypeAction<UKzEquipmentLayout, FKzArrayAssetEditor>(KzAssetCategoryBit, INVTEXT("Equipment Layout"), FColor::FromHex("#2A9D8F"), { INVTEXT("Gameplay") }, LayoutTabs);
	RegisterAssetTypeAction<UKzInputProfile, FKzArrayAssetEditor>(KzAssetCategoryBit, INVTEXT("Input Profile"), FColor::FromHex("#00CBA9"), { INVTEXT("Input") }, InputTabs);

	TArray<FKzArrayEditorTabConfig> CapabilityTabs;
	{
		FKzArrayEditorTabConfig CapabilitiesTab(GET_MEMBER_NAME_CHECKED(UKzCapabilitySet, Capabilities), INVTEXT("Capability"), INVTEXT("Capabilities"), MakeShared<FKzCapabilitySetRowCustomizer>());
		CapabilitiesTab.ImmutableRowsSource = &BuildCapabilitySetInheritedRows;
		CapabilityTabs.Add(CapabilitiesTab);
	}

	RegisterAssetTypeAction<UKzCapabilitySet, FKzArrayAssetEditor>(KzAssetCategoryBit, INVTEXT("Capability Set"), FColor::FromHex("#E76F51"), { INVTEXT("Gameplay") }, CapabilityTabs);

	RegisterAssetTypeAction<UKzComboGraph, FKzComboEditor>(KzAssetCategoryBit, INVTEXT("Combo"), FColor::FromHex("#C8553D"), { INVTEXT("Combat") });
	RegisterAssetTypeAction<UKzDefenseGraph, FKzGraphEditor>(KzAssetCategoryBit, INVTEXT("Defense"), FColor::FromHex("#3D7FC8"), { INVTEXT("Combat") });
	RegisterAssetTypeAction<UKzCombatConfig>(KzAssetCategoryBit, INVTEXT("Combat Config"), FColor::FromHex("#E8893B"), { INVTEXT("Combat") });
	RegisterAssetTypeAction<UKzAttackSet>(KzAssetCategoryBit, INVTEXT("Attack Set"), FColor::FromHex("#D9663F"), { INVTEXT("Combat") });
	RegisterAssetTypeAction<UKzEngagementConfig>(KzAssetCategoryBit, INVTEXT("Engagement Config"), FColor::FromHex("#C9743A"), { INVTEXT("Combat") });
	RegisterAssetTypeAction<UKzTimeStop>(KzAssetCategoryBit, INVTEXT("Time Stop"), FColor::FromHex("#E3A23B"), { INVTEXT("Combat") });
	RegisterAssetTypeAction<UKzReactionDirections>(KzAssetCategoryBit, INVTEXT("Reaction Directions"), FColor::FromHex("#F4A261"), { INVTEXT("Combat") });
	RegisterAssetTypeAction<UKzLightingProfile>(KzAssetCategoryBit, INVTEXT("Lighting Profile"), FColor::FromHex("#F5C542"), { INVTEXT("Lighting") });
	RegisterAssetTypeAction<UKzCameraProfile>(KzAssetCategoryBit, INVTEXT("Camera Profile"), FColor::FromHex("#F5A524"), { INVTEXT("Camera") });
	RegisterAssetTypeAction<UKzMovementProfile>(KzAssetCategoryBit, INVTEXT("Movement Profile"), FColor::FromHex("#A4C639"), { INVTEXT("Movement") });
	RegisterAssetTypeAction<UKzHoldProfile>(KzAssetCategoryBit, INVTEXT("Hold Profile"), FColor::FromHex("#A4C639"), { INVTEXT("Interaction") });
	RegisterAssetTypeAction<UKzCheckpointGraph, FKzGraphEditor>(KzAssetCategoryBit, INVTEXT("Checkpoint Graph"), FColor::FromHex("#E8893B"), { INVTEXT("Gameplay") });
	KzCheckpointEditor::Register();
	RegisterAssetTypeAction<UKzLevelGraph, FKzLevelGraphEditor>(KzAssetCategoryBit, INVTEXT("Level Graph"), FColor::FromHex("#8878DA"), { INVTEXT("Gameplay") });
	KzLevelEditor::Register();
	KzAnimationPreview::RegisterMontagePreview();
	KzComboNodeBodies::Register();

	RegisterClassLayout<UKzFactionSettings, FKzFactionSettingsCustomization>();
	RegisterClassLayout<AKzLightingRig, FKzLightingRigCustomization>();

	ISequencerModule& SequencerModule = FModuleManager::LoadModuleChecked<ISequencerModule>(TEXT("Sequencer"));
	LightingTrackEditorHandle = SequencerModule.RegisterTrackEditor(FOnCreateTrackEditor::CreateStatic(&FKzLightingTrackEditor::CreateTrackEditor));
	RegisterPropertyLayout<FKzHitDirection, FKzHitDirectionCustomization>();
	RegisterPropertyLayout<FKzAnimTime, FKzAnimTimeCustomization>();
	RegisterPropertyLayout<FKzTimeStops, FKzTimeStopsCustomization>();
	RegisterPropertyLayout<FKzAnimPropertyMapping, FKzAnimPropertyMappingCustomization>();
	RegisterPropertyLayout<FKzAnimDatabaseMapping, FKzAnimDatabaseMappingCustomization>();
	RegisterPropertyLayout<FKzCheckpointNodeRef, FKzCheckpointNodeRefCustomization>();
	RegisterPropertyLayout<FKzLevelGateRef, FKzLevelGateRefCustomization>();

	// Replaces GAS's, registered by GameplayAbilitiesEditor in an earlier loading phase. By name: GAS doesn't export the struct.
	FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").RegisterCustomPropertyTypeLayout(GameplayTagPropertyMappingName, FOnGetPropertyTypeCustomizationInstance::CreateStatic(&FKzGameplayTagPropertyMappingCustomization::MakeInstance));

	RegisterComponentVisualizer<UKzEngagementComponent, FKzEngagementVisualizer>();
	RegisterComponentVisualizer<UKzSpawnComponent, FKzSpawnVisualizer>();
	RegisterComponentVisualizer<UKzEncounterComponent, FKzEncounterVisualizer>();

	// This module loads after the editor gathers its actor factories, so the item one is added by hand.
	if (GEditor)
	{
		UItemDefinitionActorFactory* ItemActorFactory = NewObject<UItemDefinitionActorFactory>();
		GEditor->ActorFactories.Add(ItemActorFactory);
		if (UPlacementSubsystem* PlacementSubsystem = GEditor->GetEditorSubsystem<UPlacementSubsystem>())
		{
			PlacementSubsystem->RegisterAssetFactory(ItemActorFactory);
		}
	}
}

void FKzGameplayEditorModule::OnShutdownModule()
{
	if (ISequencerModule* SequencerModule = FModuleManager::GetModulePtr<ISequencerModule>(TEXT("Sequencer")))
	{
		SequencerModule->UnRegisterTrackEditor(LightingTrackEditorHandle);
	}

	if (FPropertyEditorModule* PropertyEditorModule = FModuleManager::GetModulePtr<FPropertyEditorModule>("PropertyEditor"))
	{
		PropertyEditorModule->UnregisterCustomPropertyTypeLayout(GameplayTagPropertyMappingName);
	}

	KzAnimationPreview::Unregister(UKzAnimationSource_MontageBase::StaticClass());
	KzComboNodeBodies::Unregister();
	KzCheckpointEditor::Unregister();
	KzLevelEditor::Unregister();
	FKzGameplayEditorStyle::Shutdown();
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FKzGameplayEditorModule, KzGameplayEditor);