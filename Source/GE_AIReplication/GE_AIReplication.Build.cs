// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class GE_AIReplication : ModuleRules
{
	public GE_AIReplication(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"Mover",
            "NetworkPrediction",
            "GameplayTags",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			"AIReplicationCore",
			"AIReplicationNet"
		});

		PrivateDependencyModuleNames.AddRange(new string[] {
			"Json",
			"JsonUtilities",
			"MotionWarping"
		});

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "AnimGraph", "BlueprintGraph", "KismetCompiler", "NetCore", "TraceLog", "TraceServices", "RHI" });
		}

		PublicIncludePaths.AddRange(new string[] {
			"GE_AIReplication",
			"GE_AIReplication/Templates/Platforming",
			"GE_AIReplication/Templates/Platforming/Animation",
			"GE_AIReplication/Templates/Combat",
			"GE_AIReplication/Templates/Combat/AI",
			"GE_AIReplication/Templates/Combat/Animation",
			"GE_AIReplication/Templates/Combat/Gameplay",
			"GE_AIReplication/Templates/Combat/Interfaces",
			"GE_AIReplication/Templates/Combat/UI",
			"GE_AIReplication/Templates/SideScrolling",
			"GE_AIReplication/Templates/SideScrolling/AI",
			"GE_AIReplication/Templates/SideScrolling/Gameplay",
			"GE_AIReplication/Templates/SideScrolling/Interfaces",
			"GE_AIReplication/Templates/SideScrolling/UI"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
