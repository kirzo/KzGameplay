// Copyright 2026 kirzo

using UnrealBuildTool;

public class KzGameplayDialogue : ModuleRules
{
	public KzGameplayDialogue(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"GameplayTags",
				"KzCinematics",
				"KzDialogue",
				"KzGameplay",
				"KzLib",
				"ScriptableFramework"
			}
			);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CoreUObject",
				"Engine",
				"KzGraph",
				"LevelSequence"
			}
			);
	}
}