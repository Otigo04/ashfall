using UnrealBuildTool;

public class Ashfall : ModuleRules
{
	public Ashfall(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Unity builds merge .cpp files; the imported code has same-named helpers in anonymous namespaces (Load, Facing) that then collide.
		bUseUnity = false;

		// Headers live next to their .cpp in feature folders (Core/, Player/, ...).
		// Include them as "Core/AshfallLog.h" via the module root.
		PublicIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "GameplayTags", "NetCore",
			"UMG", "AIModule", "DeveloperSettings", "CoreOnline", "AssetRegistry"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate", "SlateCore", "AnimationCore", "NavigationSystem", "GameplayTasks"
		});

		// OnlineSubsystem / OnlineSubsystemUtils are added once session code exists (Steam session step).
	}
}
