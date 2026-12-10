using UnrealBuildTool;

public class AIReplicationNet : ModuleRules
{
	public AIReplicationNet(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(
            new string[]
            {
                "Core",
                "CoreUObject",
                "Engine",
                "OnlineSubsystem"
            }
        );

		PrivateDependencyModuleNames.AddRange(new string[] { "AIReplicationCore", "OnlineSubsystemUtils", "Slate", "SlateCore", "InputCore", "Sockets", "Networking" });
	}
}
