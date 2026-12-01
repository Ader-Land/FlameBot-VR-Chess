using UnrealBuildTool;

public class FlameBot : ModuleRules
{
	public FlameBot(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"HeadMountedDisplay",
			"XRBase",
			"PhysicsCore",
			"FlameBotPlugin",
			"NetCore",
			"Sockets",
			"OnlineSubsystem",
			"OnlineSubsystemUtils"
		});
	}
}
