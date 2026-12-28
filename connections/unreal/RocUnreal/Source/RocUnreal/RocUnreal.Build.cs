// The ROC plugin for Unreal Engine: ROS 2 topics through "roc osc".

using UnrealBuildTool;

public class RocUnreal : ModuleRules
{
	public RocUnreal(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "Networking", "Sockets" });
	}
}
