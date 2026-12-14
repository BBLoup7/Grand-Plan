using UnrealBuildTool;

public class GrandPlanTarget : TargetRules
{
	public GrandPlanTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "GrandPlanSim", "GrandPlan" });
	}
}
