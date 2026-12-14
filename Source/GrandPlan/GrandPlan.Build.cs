using UnrealBuildTool;

// The game: a subsystem that owns the simulated world and the Slate user interface.
public class GrandPlan : ModuleRules
{
	public GrandPlan(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bEnableExceptions = true;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "GrandPlanSim" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "InputCore" });
		bUseUnity = false;
	}
}
