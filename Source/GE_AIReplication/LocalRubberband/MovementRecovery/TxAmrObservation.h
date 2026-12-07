#pragma once
#include <cmath>
namespace TxAmrObservation {
constexpr double ToleranceCm=10., HoldSeconds=.25, MaxSampleGap=.1;
// Current observation, not an engine frame-aligned proof. Reset on gaps/invalid samples.
inline bool Update(double now,double distance,bool eligible,double& since,double& last) {
    if (!eligible || !std::isfinite(now) || !std::isfinite(distance) || distance<0. || distance>ToleranceCm) {
        since=-1.; last=-1.; return false;
    }
    if (since<0. || last<0. || now<last || now-last>MaxSampleGap) since=now;
    last=now;
    return now-since>=HoldSeconds;
}
}
