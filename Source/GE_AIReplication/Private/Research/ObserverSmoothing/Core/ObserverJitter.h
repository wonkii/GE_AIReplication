#pragma once
#include <cmath>

namespace ObserverJitter
{
    // True means a new timing epoch; caller must discard old buffered states.
    inline bool Update(double Arrival, float Stamp, float MaxGap, double& LastArrival,
        float& LastStamp, float& Jitter, float& LastGap)
    {
        if (!std::isfinite(Arrival) || !std::isfinite(Stamp) || Stamp <= 0.f) { return false; }
        const double Gap = LastArrival >= 0.0 ? Arrival - LastArrival : 0.0;
        // A large backward jump is treated as a timestamp epoch reset, not ordinary reordering.
        // 5 s is deliberately much larger than the tested 50–350 ms jitter range.
        if (LastArrival < 0.0 || Gap < 0.0 || Gap > MaxGap || LastStamp - Stamp > 5.f)
        {
            LastArrival = Arrival; LastStamp = Stamp; Jitter = 0.f; LastGap = 0.f;
            return true;
        }
        if (Stamp <= LastStamp) { return false; }
        LastGap = static_cast<float>(Gap);
        const double D = Gap - static_cast<double>(Stamp - LastStamp);
        Jitter += (static_cast<float>(std::abs(D)) - Jitter) / 16.f;
        LastStamp = Stamp; LastArrival = Arrival;
        return false;
    }
}
