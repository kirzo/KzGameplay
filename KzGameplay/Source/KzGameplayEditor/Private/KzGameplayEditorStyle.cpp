// Copyright 2026 kirzo

#include "KzGameplayEditorStyle.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"

FKzGameplayEditorStyle::FKzGameplayEditorStyle()
	: TKzEditorStyle_Base(FName("KzGameplayEditorStyle"))
{
	SetupPluginResources(TEXT("KzGameplay"));

	// Lets an icon of this set wear the editor's overlays, such as the "+" badge of the add buttons
	SetParentStyleName(FAppStyle::GetAppStyleSetName());

	// White line icon for lists, tabs and menus; colour figure for the Content Browser
	for (const TCHAR* Asset : { TEXT("InputProfile"), TEXT("ItemDefinition"), TEXT("EquipmentLayout"), TEXT("CapabilitySet"), TEXT("SteeringProfile"), TEXT("ComboGraph"), TEXT("DefenseGraph"), TEXT("CombatConfig"), TEXT("AttackSet"), TEXT("TimeStop"), TEXT("ReactionDirections"), TEXT("HoldProfile"), TEXT("CheckpointGraph"), TEXT("LevelGraph"), TEXT("MovementProfile") })
	{
		Set(*FString::Printf(TEXT("ClassIcon.Kz%s"), Asset), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Asset, TEXT(".svg")), FVector2D(16.0f, 16.0f)));
		Set(*FString::Printf(TEXT("ClassThumbnail.Kz%s"), Asset), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Asset + TEXT("Color"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));
	}

	// Components only show the small icon, in the component tree and the Add Component menu
	for (const TCHAR* Component : { TEXT("Interactable"), TEXT("Interactor"), TEXT("InteractableGroup"), TEXT("Sensor"), TEXT("Sensable"), TEXT("Inventory"), TEXT("Save"), TEXT("AnimLayer"), TEXT("Faction"), TEXT("Engagement"), TEXT("FactWatcher"), TEXT("Breathing"), TEXT("LookAt") })
	{
		Set(*FString::Printf(TEXT("ClassIcon.Kz%sComponent"), Component), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Component, TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	}

	// A component that holds or applies one of the assets above wears that asset's icon
	const TCHAR* const AssetComponents[][2] = {
		{ TEXT("Capability"), TEXT("CapabilitySet") },
		{ TEXT("InputHandler"), TEXT("InputProfile") },
		{ TEXT("Equipment"), TEXT("EquipmentLayout") },
		{ TEXT("Item"), TEXT("ItemDefinition") },
		{ TEXT("Steering"), TEXT("SteeringProfile") },
	};
	for (const auto& Pair : AssetComponents)
	{
		Set(*FString::Printf(TEXT("ClassIcon.Kz%sComponent"), Pair[0]), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Pair[1], TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	}

	// Scriptable tasks and conditions wear the icon of what they act on, badged where two share it; ScriptableFramework tints them
	const TCHAR* const ScriptableObjects[][2] = {
		{ TEXT("ScriptableTask_GrantCapability"), TEXT("ScriptableTask_GrantCapability") },
		{ TEXT("ScriptableCondition_HasCapability"), TEXT("ScriptableCondition_HasCapability") },
		{ TEXT("ScriptableCondition_Attitude"), TEXT("ScriptableCondition_Attitude") },
		{ TEXT("ScriptableTask_EquipItem"), TEXT("EquipmentLayout") },
		{ TEXT("ScriptableTask_StowItem"), TEXT("ScriptableTask_StowItem") },
		{ TEXT("ScriptableTask_GrantItem"), TEXT("ItemDefinition") },
		{ TEXT("ScriptableTask_SetDataLayer"), TEXT("ScriptableTask_SetDataLayer") },
		{ TEXT("ScriptableTask_SetEnabled"), TEXT("ScriptableTask_SetEnabled") },
		{ TEXT("ScriptableTask_LinkAnimLayers"), TEXT("AnimLayer") },
		{ TEXT("ScriptableTask_LinkAnimLayerByQuery"), TEXT("AnimLayer") },
		{ TEXT("ScriptableTask_CinematicMode"), TEXT("ScriptableTask_CinematicMode") },
		{ TEXT("ScriptableTask_PlayCinematic"), TEXT("ScriptableTask_PlayCinematic") },
		{ TEXT("ScriptableTask_PressInput"), TEXT("ScriptableTask_PressInput") },
		{ TEXT("ScriptableTask_LookAt"), TEXT("LookAt") },
		{ TEXT("ScriptableTask_GoTo"), TEXT("ScriptableTask_GoTo") },
		{ TEXT("ScriptableTask_SetLightingProfile"), TEXT("LightingProfile") },
		{ TEXT("ScriptableTask_SwitchToCamera"), TEXT("CameraRig") },
		{ TEXT("ScriptableTask_PlayCameraImpulse"), TEXT("ScriptableTask_PlayCameraImpulse") },
		{ TEXT("ScriptableTask_StartEncounter"), TEXT("Encounter") },
		{ TEXT("KzEncounterCondition_Defeated"), TEXT("KzEncounterCondition_Defeated") },
		{ TEXT("KzEncounterCondition_Time"), TEXT("KzEncounterCondition_Time") },
		{ TEXT("KzEncounterCondition_Waves"), TEXT("KzEncounterCondition_Waves") },
		{ TEXT("KzEncounterCondition_Alive"), TEXT("KzEncounterCondition_Alive") },
		{ TEXT("KzEncounterCondition_Attribute"), TEXT("KzEncounterCondition_Attribute") },
		{ TEXT("ScriptableTask_AddFact"), TEXT("ScriptableTask_AddFact") },
		{ TEXT("ScriptableTask_SetFact"), TEXT("ScriptableTask_SetFact") },
		{ TEXT("ScriptableTask_RemoveFact"), TEXT("ScriptableTask_RemoveFact") },
		{ TEXT("ScriptableCondition_Fact"), TEXT("ScriptableCondition_Fact") },
		{ TEXT("ScriptableCondition_FactsMatchQuery"), TEXT("ScriptableCondition_FactsMatchQuery") },
		{ TEXT("ScriptableTask_ActivateCheckpoint"), TEXT("ScriptableTask_ActivateCheckpoint") },
		{ TEXT("ScriptableTask_RestartFromCheckpoint"), TEXT("ScriptableTask_RestartFromCheckpoint") },
		{ TEXT("ScriptableTask_TravelToCheckpoint"), TEXT("ScriptableTask_TravelToCheckpoint") },
		{ TEXT("ScriptableCondition_IsCurrentCheckpoint"), TEXT("ScriptableCondition_IsCurrentCheckpoint") },
		{ TEXT("ScriptableTask_ForgetSaveGroup"), TEXT("ScriptableTask_ForgetSaveGroup") },
		{ TEXT("ScriptableTask_SaveGame"), TEXT("Save") },
		{ TEXT("ScriptableCondition_InteractionActionRunning"), TEXT("ScriptableCondition_InteractionActionRunning") },
	};
	for (const auto& Pair : ScriptableObjects)
	{
		Set(*FString::Printf(TEXT("ClassIcon.%s"), Pair[0]), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Pair[1], TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	}

	// Item fragments: a broken gem for the base, their own drawing, or the icon of the asset or component they feed
	const TCHAR* const Fragments[][2] = {
		{ TEXT("KzItemFragment"), TEXT("ItemFragment") },
		{ TEXT("KzItemFragment_Attack"), TEXT("Attack") },
		{ TEXT("KzItemFragment_Defense"), TEXT("Defense") },
		{ TEXT("KzItemFragment_InitialStats"), TEXT("InitialStats") },
		{ TEXT("KzItemFragment_Equippable"), TEXT("EquipmentLayout") },
		{ TEXT("KzItemFragment_Storable"), TEXT("Inventory") },
		{ TEXT("KzItemFragment_Mass"), TEXT("Mass") },
	};
	for (const auto& Pair : Fragments)
	{
		Set(*FString::Printf(TEXT("ClassIcon.%s"), Pair[0]), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Pair[1], TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	}

	// Camera: the actors placed in the level, the profile asset, the rig, and each module after what it does
	for (const TCHAR* CameraClass : { TEXT("CameraMarker"), TEXT("CameraVolume"), TEXT("CameraLimit"), TEXT("CameraZone"), TEXT("CameraProfile") })
	{
		Set(*FString::Printf(TEXT("ClassIcon.Kz%s"), CameraClass), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + CameraClass, TEXT(".svg")), FVector2D(16.0f, 16.0f)));
		Set(*FString::Printf(TEXT("ClassThumbnail.Kz%s"), CameraClass), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + CameraClass + TEXT("Color"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));
	}
	Set("ClassIcon.KzCameraRigComponent", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/CameraRig"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));

	const TCHAR* const CameraModules[][2] = {
		{ TEXT("KzCameraModule"), TEXT("CameraModule") },
		{ TEXT("KzCameraModule_DeadZone"), TEXT("CameraDeadZone") },
		{ TEXT("KzCameraModule_LookAhead"), TEXT("CameraLookAhead") },
		{ TEXT("KzCameraModule_Limits"), TEXT("CameraLimit") },
		{ TEXT("KzCameraModule_Lag"), TEXT("CameraLag") },
		{ TEXT("KzCameraModule_SplineOffset"), TEXT("CameraSplineOffset") },
		{ TEXT("KzCameraModule_Follow"), TEXT("CameraFollow") },
		{ TEXT("KzCameraModule_PositionOffset"), TEXT("CameraPositionOffset") },
		{ TEXT("KzCameraModule_Push"), TEXT("CameraPush") },
		{ TEXT("KzCameraModule_Pan"), TEXT("CameraPan") },
		{ TEXT("KzCameraModule_Arm"), TEXT("CameraArm") },
		{ TEXT("KzCameraModule_LookAt"), TEXT("CameraLookAt") },
		{ TEXT("KzCameraModule_RotationLimit"), TEXT("CameraRotationLimit") },
		{ TEXT("KzCameraModule_RotationOffset"), TEXT("CameraRotationOffset") },
		{ TEXT("KzCameraModule_Shake"), TEXT("CameraShake") },
		{ TEXT("KzCameraModule_FieldOfView"), TEXT("CameraFieldOfView") },
		{ TEXT("KzCameraModule_DepthOfField"), TEXT("CameraDepthOfField") },
		{ TEXT("KzCameraModule_FrameGroup"), TEXT("CameraFrameGroup") },
	};
	for (const auto& Pair : CameraModules)
	{
		Set(*FString::Printf(TEXT("ClassIcon.%s"), Pair[0]), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Pair[1], TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	}

	// Lighting: the profile, and the rig and volume placed in the level
	for (const TCHAR* Lighting : { TEXT("LightingProfile"), TEXT("LightingRig"), TEXT("LightingVolume") })
	{
		Set(*FString::Printf(TEXT("ClassIcon.Kz%s"), Lighting), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Lighting, TEXT(".svg")), FVector2D(16.0f, 16.0f)));
		Set(*FString::Printf(TEXT("ClassThumbnail.Kz%s"), Lighting), new FSlateVectorImageBrush(RootToContentDir(FString(TEXT("Icons/")) + Lighting + TEXT("Color"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));
	}

	// Lighting modules wear the icon of the engine actor they stand for
	const TCHAR* const LightingModules[][2] = {
		{ TEXT("KzLightingModule_Sun"), TEXT("DirectionalLight") },
		{ TEXT("KzLightingModule_SkyLight"), TEXT("SkyLight") },
		{ TEXT("KzLightingModule_HeightFog"), TEXT("ExponentialHeightFog") },
		{ TEXT("KzLightingModule_SkyAtmosphere"), TEXT("SkyAtmosphere") },
		{ TEXT("KzLightingModule_VolumetricCloud"), TEXT("VolumetricCloud") },
	};
	for (const auto& Pair : LightingModules)
	{
		Set(*FString::Printf(TEXT("ClassIcon.%s"), Pair[0]), new FSlateVectorImageBrush(FPaths::EngineContentDir() / TEXT("Editor/Slate/Starship/AssetIcons") / Pair[1] + TEXT("_16.svg"), FVector2D(16.0f, 16.0f)));
	}
	Set("ClassIcon.KzLightingModule_MaterialParameters", new FSlateImageBrush(FPaths::EngineContentDir() / TEXT("Editor/Slate/Icons/AssetIcons/MaterialParameterCollection_16x.png"), FVector2D(16.0f, 16.0f)));

	// Spawning: the point placed in the level, and its component with the same icon
	Set("ClassIcon.KzSpawnPoint", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/SpawnPoint"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	Set("ClassThumbnail.KzSpawnPoint", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/SpawnPointColor"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));
	Set("ClassIcon.KzSpawnComponent", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/SpawnPoint"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));

	// Encounters: the encounter placed in the level, and its component with the same icon
	Set("ClassIcon.KzEncounter", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/Encounter"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	Set("ClassThumbnail.KzEncounter", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/EncounterColor"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));
	Set("ClassIcon.KzEncounterComponent", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/Encounter"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));

	// Checkpoints: a pennant on its pole
	Set("ClassIcon.KzCheckpoint", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/Checkpoint"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	Set("ClassThumbnail.KzCheckpoint", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/CheckpointColor"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));

	// Levels: a portcullis for the gate placed in the level, and the two views of the Level Graph
	Set("ClassIcon.KzLevelGate", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/LevelGate"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	Set("ClassThumbnail.KzLevelGate", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/LevelGateColor"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));
	Set("KzGameplay.LevelGraph.3D", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/LevelGraph3D"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	Set("KzGameplay.LevelGraph.2D", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/LevelGraph2D"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));

	// Action Volume: the Scriptable Action's blocks inside a volume
	Set("ClassIcon.KzActionVolume", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/ActionVolume"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	Set("ClassThumbnail.KzActionVolume", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/ActionVolumeColor"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));

	// The Engagement Config asset wears its component's icon
	Set("ClassIcon.KzEngagementConfig", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/Engagement"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	Set("ClassThumbnail.KzEngagementConfig", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/EngagementColor"), TEXT(".svg")), FVector2D(64.0f, 64.0f)));

	// Combo graph nodes, on their title: an attack is the Attack fragment's sword
	Set("KzGameplay.Combo.Node.Entry", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/ComboEntry"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));
	Set("KzGameplay.Combo.Node.Attack", new FSlateVectorImageBrush(RootToContentDir(TEXT("Icons/Attack"), TEXT(".svg")), FVector2D(16.0f, 16.0f)));

	// Animation sources wear what they play: the engine's montage here, Limbic's puppeteer below
	Set("ClassIcon.KzAnimationSource_MontageBase", new FSlateVectorImageBrush(FPaths::EngineContentDir() / TEXT("Editor/Slate/Starship/AssetIcons/AnimMontage_16.svg"), FVector2D(16.0f, 16.0f)));

	// The Database fragment wears KzLib's database, and Apply Fact Set the Fact Preset's book
	if (const TSharedPtr<IPlugin> KzLibPlugin = IPluginManager::Get().FindEnabledPlugin(TEXT("KzLib")))
	{
		Set("ClassIcon.KzItemFragment_Database", new FSlateVectorImageBrush(KzLibPlugin->GetBaseDir() / TEXT("Resources/Icons/Database.svg"), FVector2D(16.0f, 16.0f)));
		Set("ClassIcon.ScriptableTask_ApplyFactSet", new FSlateVectorImageBrush(KzLibPlugin->GetBaseDir() / TEXT("Resources/Icons/Facts.svg"), FVector2D(16.0f, 16.0f)));
	}

	// KzGameplayLimbic's pose fragments and actions, direct and by query, wear Limbic's puppeteer through their bases
	if (const TSharedPtr<IPlugin> Limbic = IPluginManager::Get().FindEnabledPlugin(TEXT("Limbic")))
	{
		Set("ClassIcon.KzItemFragment_LimbicPoseBase", new FSlateVectorImageBrush(Limbic->GetBaseDir() / TEXT("Resources/Icons/Puppeteer.svg"), FVector2D(16.0f, 16.0f)));
		Set("ClassIcon.KzAnimationSource_LimbicActionBase", new FSlateVectorImageBrush(Limbic->GetBaseDir() / TEXT("Resources/Icons/Puppeteer.svg"), FVector2D(16.0f, 16.0f)));
	}

	// KzGameplayUI has no editor module: its task's icon lives in its own Resources
	if (const TSharedPtr<IPlugin> GameplayUI = IPluginManager::Get().FindEnabledPlugin(TEXT("KzGameplayUI")))
	{
		Set("ClassIcon.ScriptableTask_HideUILayers", new FSlateVectorImageBrush(GameplayUI->GetBaseDir() / TEXT("Resources/Icons/ScriptableTask_HideUILayers.svg"), FVector2D(16.0f, 16.0f)));
	}

	// Nor has KzGameplayDialogue: a speech bubble over the ring it is used from, and its task with a play badge
	if (const TSharedPtr<IPlugin> GameplayDialogue = IPluginManager::Get().FindEnabledPlugin(TEXT("KzGameplayDialogue")))
	{
		const FString DialogueIcons = GameplayDialogue->GetBaseDir() / TEXT("Resources/Icons");
		Set("ClassIcon.KzInteractiveDialogue", new FSlateVectorImageBrush(DialogueIcons / TEXT("InteractiveDialogue.svg"), FVector2D(16.0f, 16.0f)));
		Set("ClassThumbnail.KzInteractiveDialogue", new FSlateVectorImageBrush(DialogueIcons / TEXT("InteractiveDialogueColor.svg"), FVector2D(64.0f, 64.0f)));
		Set("ClassIcon.ScriptableTask_StartInteractiveDialogue", new FSlateVectorImageBrush(DialogueIcons / TEXT("ScriptableTask_StartInteractiveDialogue.svg"), FVector2D(16.0f, 16.0f)));
	}
}