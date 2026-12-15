using UnrealBuildTool;

// The simulation core: plain C++17 with no Unreal types, so the same files also build
// headless with CMake (see CMakeLists.txt) for tests and the command-line runner.
public class GrandPlanSim : ModuleRules
{
	public GrandPlanSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		// Each .cpp keeps small file-local helpers; unity builds would merge them.
		bUseUnity = false;
		// The standard library containers may throw; let them.
		bEnableExceptions = true;
		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
