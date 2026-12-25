// Copyright 2026 kirzo

using UnrealBuildTool;

public class KzGameplay : ModuleRules
{
	public KzGameplay(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(
			new string[]
			{
				"Core",
				"EnhancedInput",
				"NetCore",
				"GameplayTags",
				"GameplayAbilities",
				"GameplayTasks",
				"KzLib",
				"KzGraph",
				"KzCinematics",
				"ScriptableFramework",
				"DeveloperSettings",
				"InputCore",
				"AnimGraphRuntime",
				"PhysicsCore"
			}
			);

		PrivateDependencyModuleNames.AddRange(
			new string[]
			{
				"CoreUObject",
				"Engine",
				"CinematicCamera",
				"LevelSequence",
				"MovieScene",
				"NavigationSystem",
				"Slate",
				"SlateCore",
				"ApplicationCore",
				"ImageCore",
				"RenderCore",
				"Renderer",
				"RHI",
				"CoreOnline"
			}
			);

		// Add GameplayDebugger only in Editor/Development builds
		if (Target.bBuildDeveloperTools || (Target.Configuration != UnrealTargetConfiguration.Shipping && Target.Configuration != UnrealTargetConfiguration.Test))
		{
			PrivateDependencyModuleNames.Add("GameplayDebugger");
			PublicDefinitions.Add("WITH_GAMEPLAY_DEBUGGER=1");
		}
		else
		{
			PublicDefinitions.Add("WITH_GAMEPLAY_DEBUGGER=0");
		}
	}
}