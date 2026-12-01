#pragma once

// Pure timing policy, independent of engine types so it can be unit-tested offline.
namespace LocalRubberbandAutoPlan
{
    constexpr double CycleSeconds = 5.0;
    constexpr int CycleCount = 4;
    constexpr double TrialSeconds = CycleSeconds * CycleCount;
    constexpr int FaultCount = CycleCount - 1; // first cycle is the clean reference
    constexpr double FaultDuration = 1.2;
    constexpr double FaultTime(int Index) { return (Index + 1) * CycleSeconds + 1.5; }
    // +1 = W, -1 = S, 0 = released. No position feedback or teleport.
    constexpr int InputAt(double Elapsed)
    {
        if (Elapsed < 0.0 || Elapsed >= TrialSeconds) return 0;
        const double InCycle = Elapsed - static_cast<int>(Elapsed / CycleSeconds) * CycleSeconds;
        return InCycle < 2.0 ? 1 : InCycle < 4.0 ? -1 : 0;
    }
}
