#pragma once
#include "../../OwnerRecovery/Core/TxRecoveryState.h"
#include <cmath>

// Portable policy for the Mover integration pilot. No authority changes here.
namespace ABCIntegration
{
    constexpr double WalkFraction = 350. / 650.;
    inline TxRecovery::XY MoveIntent(TxRecovery::XY Raw, bool Walk)
    { return TxRecovery::Limit(Raw,1.)*(Walk?WalkFraction:1.); }
    inline double SmoothTime(double Jitter, bool Adaptive)
    { return Adaptive?std::clamp(.06+7.6*std::max(0.,Jitter-.010),.06,.25):.06; }
    constexpr double MaxOffsetCm=120., TeleportCm=250., MaxFrameGap=.1, MaxSampleAge=.5;
    struct Filter
    {
        TxRecovery::XY PreviousNative, Display;
        bool Ready=false;
        void Reset() { Ready=false; }
        TxRecovery::XY Update(TxRecovery::XY Native,double Dt,double Tau,bool Enabled)
        {
            if (!Ready || !Enabled || !std::isfinite(Dt) || Dt<=0. || Dt>MaxFrameGap ||
                (Native-PreviousNative).length()>TeleportCm || !std::isfinite(Tau) || Tau<=0.)
            { Ready=true; PreviousNative=Display=Native; return Display; }
            PreviousNative=Native;
            const double Alpha=1.-std::exp(-Dt/Tau);
            Display=Native+TxRecovery::Limit((Display-Native)*(1.-Alpha),MaxOffsetCm);
            return Display;
        }
    };
}
