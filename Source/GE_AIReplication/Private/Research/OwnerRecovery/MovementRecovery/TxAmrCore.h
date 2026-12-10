#pragma once
#include "../Core/TxRecoveryState.h"
#include <cstdint>

// Engine-independent, bounded replacement plan. Never grant extra simulation time.
namespace TxAmr
{
    constexpr int HistoryCount=180;
    constexpr int MaxMissing=96; // 1.6s at 60Hz
    constexpr int MinMissing=3;
    constexpr int MaxTail=30;    // 0.5s after the first fresh native input
    constexpr int MaxLedger=HistoryCount+MaxTail;
    constexpr double SendPeriod=.10;
    constexpr std::uint32_t PacketLead=128;
    constexpr int BytesPerInput=3;
    struct Intent { TxRecovery::XY move; bool jump=false; };
    inline std::uint8_t PackAxis(double x)
    { return static_cast<std::uint8_t>(std::lround(std::clamp(x,-1.,1.)*127.)+127); }
    inline bool Decode(const std::uint8_t* p,Intent& out)
    {
        if(p[0]>254 || p[1]>254 || p[2]>1) return false;
        out={{(static_cast<int>(p[0])-127)/127.,(static_cast<int>(p[1])-127)/127.},p[2]!=0};
        if(out.move.length()>1.015) return false;
        out.move=TxRecovery::Limit(out.move,1.);
        return true;
    }
    inline bool ValidRange(std::uint32_t first,int count)
    { return first!=0 && count>0 && count<=HistoryCount && first<=UINT32_MAX-static_cast<std::uint32_t>(count-1); }
    struct Plan { int firstFrame=0; int count=0; std::uint32_t firstSequence=0; };
    inline bool MakePlan(int anchorFrame,std::uint32_t anchor,int closeFrame,std::uint32_t close,Plan& out)
    {
        if(anchor==0 || close<=anchor || close-anchor-1<MinMissing || close-anchor-1>MaxMissing) return false;
        const int missing=static_cast<int>(close-anchor-1);
        const auto span=static_cast<std::int64_t>(closeFrame)-anchorFrame;
        // No extra time: if the server interval is shorter than the input gap,
        // recover only the newest missing inputs that fit observed server slots.
        if(anchorFrame<0 || span<MinMissing+1 || span>MaxMissing+MaxTail+1) return false;
        const int n=std::min(missing,static_cast<int>(span-1));
        out={closeFrame-n,n,close-static_cast<std::uint32_t>(n)}; return true;
    }
    inline bool IsReplaceable(std::uint32_t native,std::uint32_t anchor)
    { return native==0 || native==anchor; }
    inline bool Matches(Intent a,Intent b)
    { return a.jump==b.jump && (a.move-b.move).length()<=.025; }
    inline TxRecovery::XY Step(TxRecovery::XY& velocity,Intent input,double speed,double accel,double brake,double dt)
    {
        velocity=TxRecovery::AdvanceVelocity(velocity,input.move,speed,accel,brake,dt);
        return velocity*dt;
    }
    // Shared live input budget while a verified debt is being consumed. This is
    // intentionally a temporary reduction of live progress, not extra old time.
    constexpr double LiveFraction=.55;
    constexpr double RecoveryFraction=.45;
    constexpr double DebtEpsilon=.35;
    inline double Dot(TxRecovery::XY a,TxRecovery::XY b) { return a.x*b.x+a.y*b.y; }
    struct ProgressiveStep { TxRecovery::XY live, velocity; };
    inline ProgressiveStep PlanStep(TxRecovery::XY prior,TxRecovery::XY intent,TxRecovery::XY debt,
                                    double speed,double accel,double brake,double dt)
    {
        if(dt<=0. || speed<=0.) return {};
        const auto live=TxRecovery::Limit(intent,1.)*(speed*LiveFraction);
        const auto repay=TxRecovery::Limit(debt*(1./dt),speed*RecoveryFraction);
        const auto wanted=TxRecovery::Limit(live+repay,speed);
        const double rate=std::max(0.,std::max(accel,brake));
        const auto result=TxRecovery::Limit(prior+TxRecovery::Limit(wanted-prior,rate*dt),speed);
        return {live,result};
    }
    // Actual displacement, not the requested velocity, settles a signed debt.
    // The live share is intentionally throttled; this does not promise all
    // present input travel plus all historical travel at the same speed cap.
    inline TxRecovery::XY Settle(TxRecovery::XY debt,TxRecovery::XY actual,TxRecovery::XY live,double dt)
    { return debt-(actual-live*dt); }
    // Presentation-only relative reconciliation. Never add historical server
    // displacement again after native prediction has already applied it.
    inline TxRecovery::XY ClientVelocity(TxRecovery::XY prior,TxRecovery::XY intent,
                                        TxRecovery::XY residual,TxRecovery::XY nativeVelocity,double speed,double accel,double brake,
                                        double dt,bool active)
    {
        if(dt<=0. || speed<=0.) return {};
        const auto live=active?TxRecovery::Limit(intent,1.)*(speed*LiveFraction):TxRecovery::Limit(nativeVelocity,speed);
        const auto correction=TxRecovery::Limit(residual*4.,speed*.70);
        auto desired=live+correction;
        // If both are travelling in the same direction and Display is ahead,
        // prefer slowing to walking backwards. Still permit lateral correction.
        if (active && intent.length()>.1)
        {
            const auto dir=intent*(1./intent.length());
            if (Dot(nativeVelocity,dir)>speed*.1 && Dot(residual,dir)<0. && Dot(desired,dir)<0.)
                desired=desired-dir*Dot(desired,dir);
        }
        const double cap=speed*1.15; // display only, not authority or collision
        desired=TxRecovery::Limit(desired,cap);
        return TxRecovery::Limit(prior+TxRecovery::Limit(desired-prior,std::max(accel,brake)*dt),cap);
    }
}
