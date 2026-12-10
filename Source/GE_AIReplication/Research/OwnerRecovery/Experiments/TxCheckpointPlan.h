#pragma once
#include "TxTestPlan.h"
#include <cmath>
namespace TxCheckpoint {
constexpr int Patterns=14, Conditions=3, MaxRepeats=3, CasesPerRepeat=Patterns*Conditions*2;
constexpr double LossAt=2., StopAt=4.5, EndAt=18.;
constexpr double ManualStopAt=10., StableSeconds=1., MaxStableSampleGap=.1, PositionToleranceCm=10., SpeedToleranceCmS=5., DebtToleranceCm=.1;
inline double InputStop(bool manual) { return manual?ManualStopAt:StopAt; }
// Observed quiet state only; not proof of recovered historical motion.
struct StableGate {
    double since=-1., last=-1.;
    bool Update(double t,bool eligible) {
        if (!eligible || !std::isfinite(t) || t<ManualStopAt) { since=last=-1.; return false; }
        if (since<0. || last<0. || t<=last || t-last>MaxStableSampleGap) since=t;
        last=t; return t-since>=StableSeconds;
    }
};
inline bool Near(double v,double limit) { return std::isfinite(v) && v>=0. && v<=limit; }
constexpr double ManualFirstLead=15., RegularLead=1.;
inline double Lead(bool manual,int id,int first) { return manual && id==first?ManualFirstLead:RegularLead; }
inline double VisualHold(bool manual) { return manual?0.:3.; }
inline TxTest::Case Get(int id) {
    const int pair=id/2,c=pair%Conditions;
    return {id,(pair/Conditions)%Patterns,c,pair/(Patterns*Conditions),c==1?.25:c==2?1.2:0.};
}
inline double Window(int condition) { return condition==1?.25:1.2; }
inline int Next(int start,int worker,int workers,int repeats,int pair=-1) {
    const int count=CasesPerRepeat*repeats;
    for(int i=start;i<count;++i)
        if((i/(2*Conditions))%workers==worker && (pair<0 || i/2==pair)) return i;
    return count;
}
inline TxTest::Input Intent(int p,double t,double onset,double window,bool manual=false) {
    using I=TxTest::Input;
    if(t<0. || t>=InputStop(manual)) return {0,0};
    if(t<onset) return p>=7?I{1,0}:I{0,0};
    const double u=(t-onset)/window;
    switch(p%7) {
        case 0: return {0,0};
        case 1: return {1,0};
        case 2: return u<.5?I{1,0}:I{0,1};
        case 3: return u<.5?I{1,0}:I{-1,0};
        case 4: return u<1./3?I{1,0}:u<2./3?I{0,1}:I{-1,0};
        case 5: return u<.25?I{1,0}:u<.5?I{0,1}:u<.75?I{-1,0}:I{0,-1};
        case 6: return u<.5?I{1,0}:I{0,0};
    }
    return {0,0};
}
}
