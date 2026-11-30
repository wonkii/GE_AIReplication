#pragma once
#include "CoreMinimal.h"
class UWorld;

// Debug-only manual lab; no changes to native CMC correction or server gameplay.
namespace LocalRubberbandManual
{
    bool IsManualMap(const UWorld* World);
    void Start(UWorld* World, const TArray<FString>& Args);
    void Inject(UWorld* World, float Cm);
    void Burst(UWorld* World, int32 Ms);
    void Stop(UWorld* World);
}
