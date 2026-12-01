using UnrealBuildTool;
using System.Collections.Generic;

public class FlameBotTarget : TargetRules
{
	public FlameBotTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.V6;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("FlameBot");
	}
}
