// Copyright 2026 kirzo

using UnrealBuildTool;

public class KzGameplayUncooked : ModuleRules
{
	public KzGameplayUncooked(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateDependencyModuleNames.AddRange(
			new string[] {
				"Core",
				"CoreUObject",
				"Engine",
				"UnrealEd",
				"BlueprintGraph",
				"AnimGraph",
				"KzGameplay"
			});
	}
}