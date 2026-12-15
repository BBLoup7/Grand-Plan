using UnrealBuildTool;

public class GrandPlanEditorTarget : TargetRules
{
	public GrandPlanEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "GrandPlanSim", "GrandPlan" });
	}
}
