#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
namespace TxRecovery
{
    enum class Phase { Normal, Waiting, Recovering };
    inline bool IsNewer(std::uint32_t a,std::uint32_t b) { const auto d=a-b; return d!=0 && d<0x80000000u; }
    // Recent native input commands per update, NOT a guarantee of execution or approval.
    constexpr int InputHistoryCount=18;
    constexpr double AckStallSeconds=.040;
    constexpr double EarlyGuardSeconds=.016;
    constexpr double RecoveryConfirmSeconds=.016;
    struct State
    {
        Phase phase=Phase::Normal;
        std::uint32_t lastAck=0;
        double lastProgress=0., firstResume=0.;
        int resumeAdvances=0;
        bool initialized=false;
        void update(double now,std::uint32_t produced,std::uint32_t ack,bool nativeJump=false)
        {
            if (!initialized) { initialized=true; lastProgress=now; }
            const bool progress=ack!=0 && IsNewer(ack,lastAck) && !IsNewer(ack,produced);
            const double age=now-lastProgress;
            if (progress)
            {
                lastAck=ack; lastProgress=now;
                if (phase==Phase::Waiting)
                {
                    if (resumeAdvances==0 || age>=AckStallSeconds) { resumeAdvances=1; firstResume=now; }
                    else ++resumeAdvances;
                    // One late buffered input is not sufficient evidence of restoration.
                    if (resumeAdvances>=2 && now-firstResume>=RecoveryConfirmSeconds)
                    { phase=Phase::Recovering; resumeAdvances=0; }
                }
            }
            // Protect an anomalous frame before the stall timer expires. This is only a
            // presentation heuristic based on observed ACK progress, never fault-injector state.
            const bool pending=lastAck!=0 && IsNewer(produced,lastAck);
            const double sinceProgress=now-lastProgress;
            if (pending && (sinceProgress>=AckStallSeconds || (nativeJump && sinceProgress>=EarlyGuardSeconds)))
            {
                if (phase!=Phase::Waiting) { phase=Phase::Waiting; resumeAdvances=0; }
                else if (sinceProgress>=AckStallSeconds) resumeAdvances=0;
            }
        }
        void finishRecovery() { if(phase==Phase::Recovering) phase=Phase::Normal; }
    };
    struct XY
    {
        double x=0., y=0.;
        XY operator+(XY b) const { return {x+b.x,y+b.y}; }
        XY operator-(XY b) const { return {x-b.x,y-b.y}; }
        XY operator*(double s) const { return {x*s,y*s}; }
        double length() const { return std::hypot(x,y); }
    };
    inline XY Limit(XY v,double max)
    {
        const double l=v.length(); return l>max && l>0.?v*(max/l):v;
    }
    inline bool IsNativeJump(XY delta,double maxSpeed,double dt)
    {
        // Allow normal fixed-tick interpolation noise; this is a gross-step guard,
        // not a server speed/cheat validator. Do not extrapolate hitches.
        return dt>0. && dt<=.05 && maxSpeed>0. && delta.length()>1.+1.35*maxSpeed*dt;
    }
    // Presentation-only planar approximation using the same speed/accel/brake settings.
    inline XY AdvanceVelocity(XY v,XY intent,double speed,double accel,double brake,double dt)
    {
        intent=Limit(intent,1.);
        const XY target=intent*speed;
        const double rate=intent.length()<1.e-6?brake:accel;
        return Limit(v+Limit(target-v,std::max(0.,rate)*dt),speed);
    }
    // Limit both extra correction AND the full visible step. Do not apply this in Waiting.
    inline XY RecoveryStep(XY previous,XY velocity,XY target,double maxSpeed,double dt)
    {
        if(dt<=0.) return previous;
        const XY predicted=previous+velocity*dt;
        const XY error=target-predicted;
        const double speed=std::clamp(error.length()*5.,60.,500.);
        const XY desired=predicted+Limit(error,speed*dt);
        return previous+Limit(desired-previous,(std::max(0.,maxSpeed)+400.)*dt);
    }
}
