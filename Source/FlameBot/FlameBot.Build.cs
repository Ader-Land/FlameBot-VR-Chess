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
			"RenderCore",
			"FlameBotPlugin",
			"NetCore",
			"Sockets",
			"OnlineSubsystem",
			"OnlineSubsystemUtils",
			"Slate",
			"SlateCore"
		});
	}
}
