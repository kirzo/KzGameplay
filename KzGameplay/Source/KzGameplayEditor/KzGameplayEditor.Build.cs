// Copyright 2026 kirzo

using UnrealBuildTool;

public class KzGameplayEditor : ModuleRules
{
	public KzGameplayEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[] {
				"KzGameplay",
				"KzLibEditor",
				"KzGraphEditor"
			});

		PrivateDependencyModuleNames.AddRange(
			new string[] {
				"Core",
				"KzLib",
				"KzGraph",
				"KzAI",
				"KzLighting",
				"CoreUObject",
				"Engine",
				"GameplayTags",
				"GameplayTagsEditor",
				"GameplayAbilities",
				"EnhancedInput",
				"InputEditor",
				"AssetTools",
				"AssetRegistry",
				"Slate",
				"SlateCore",
				"UnrealEd",
				"EditorFramework",
				"LevelEditor",
				"ComponentVisualizers",
				"PropertyEditor",
				"InputCore",
				"Projects",
				"ApplicationCore",
				"BlueprintGraph",
				"ToolWidgets",
				"AdvancedPreviewScene",
				"ContentBrowser",
				"MovieScene",
				"MovieSceneTools",
				"Sequencer",
				"SequencerCore",
				"ToolMenus",
				"SourceControl"
			});
	}
}