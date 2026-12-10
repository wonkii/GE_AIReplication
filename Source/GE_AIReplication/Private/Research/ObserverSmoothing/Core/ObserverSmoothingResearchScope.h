#pragma once
#include "Engine/World.h"

namespace ObserverSmoothingResearchScope
{
    bool IsBatchActive();
    inline bool IsMap(const UWorld* World, const TCHAR* Name)
    {
        if (!World || !World->IsGameWorld()) { return false; }
        const FString Map = World->GetMapName();
        return Map == Name || Map.EndsWith(FString(TEXT("_")) + Name);
    }
    inline bool IsC(const UWorld* World) { return IsMap(World, TEXT("Lv_ObserverSmoothing")); }
    inline bool IsA(const UWorld* World) { return IsMap(World, TEXT("Lv_Jang")); }
}
