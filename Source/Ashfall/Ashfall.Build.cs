using UnrealBuildTool;

public class Ashfall : ModuleRules
{
	public Ashfall(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// Headers live next to their .cpp in feature folders (Core/, Player/, ...).
		// Include them as "Core/AshfallLog.h" via the module root.
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayTags", "NetCore"
		});

		// OnlineSubsystem / OnlineSubsystemUtils are added once session code exists (Steam session step).
	}
}
