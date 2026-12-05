#pragma once
// Client-side packet emulation only. Order reversed on alternating repetitions.
namespace LocalRubberbandResearchPlan
{
    struct Profile { const char* Name; int OutMin, OutMax, InMin, InMax, OutLoss, InLoss; bool Burst; };
    constexpr Profile Profiles[] = {
        {"N0",0,0,0,0,0,0,false},
        {"L200_RX",0,0,200,200,0,0,false},
        {"L200_TX",200,200,0,0,0,0,false},
        {"L100_BOTH",100,100,100,100,0,0,false},
        {"J100_300_RX",0,0,100,300,0,0,false},
        {"J100_300_TX",100,300,0,0,0,0,false},
        {"P3_RX",0,0,0,0,0,3,false},
        {"P3_TX",0,0,0,0,3,0,false},
        {"BURST_BOTH",0,0,0,0,0,0,true}
    };
    constexpr int Count=sizeof(Profiles)/sizeof(Profiles[0]);
    constexpr int Repeats=3, Total=Count*Repeats;
    constexpr int Index(int Trial) { const int R=Trial/Count, I=Trial%Count; return R%2 ? Count-1-I : I; }
    constexpr const Profile& At(int Trial) { return Profiles[Index(Trial)]; }
}
