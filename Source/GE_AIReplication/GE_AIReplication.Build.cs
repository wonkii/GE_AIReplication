// Copyright Epic Games, Inc. All Rights Reserved.
using UnrealBuildTool;
using System.IO;

public class GE_AIReplication : ModuleRules
{
    public GE_AIReplication(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        // This game module exposes no C++ headers to other project modules.
        PrivateDependencyModuleNames.AddRange(new string[] {
            "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
            "Mover", "NetworkPrediction", "GameplayTags", "AIModule",
            "StateTreeModule", "GameplayStateTreeModule", "UMG", "Slate",
            "AIReplicationCore", "AIReplicationNet", "Json", "JsonUtilities", "MotionWarping"
        });

        // Module-relative includes, e.g. Research/OwnerRecovery/Mover/....
        PrivateIncludePaths.Add(Path.Combine(ModuleDirectory, "Private"));

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[] {
                "UnrealEd", "AnimGraph", "BlueprintGraph", "KismetCompiler",
                "NetCore", "TraceLog", "TraceServices", "RHI"
            });
        }
    }
}
