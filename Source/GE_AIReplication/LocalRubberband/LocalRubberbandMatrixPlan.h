#pragma once
namespace LocalRubberbandMatrixPlan
{
    struct Trial { const char* Name; int Angle; double Seconds; int TX, RX; };
    constexpr Trial Trials[] = {
        {"N0_A000",0,0,0,0},{"N0_A045",45,0,0,0},{"N0_A090",90,0,0,0},{"N0_A135",135,0,0,0},{"N0_A180",180,0,0,0},
        {"TX0500_A000",0,.5,100,0},{"TX0500_A045",45,.5,100,0},{"TX0500_A090",90,.5,100,0},{"TX0500_A135",135,.5,100,0},{"TX0500_A180",180,.5,100,0},
        {"TX0100_A180",180,.1,100,0},{"TX0250_A180",180,.25,100,0},{"TX1000_A180",180,1.,100,0},{"TX1200_A180",180,1.2,100,0},
        {"RX0500_A180",180,.5,0,100},{"BOTH0500_A180",180,.5,100,100}
    };
    constexpr int Count=sizeof(Trials)/sizeof(Trials[0]), Repeats=5, Total=Count*Repeats;
    // A coprime stride and rotating start avoid a fixed condition order.
    constexpr int Index(int i) { return ((i%Count)*5 + (i/Count)*3)%Count; }
    constexpr const Trial& At(int i) { return Trials[Index(i)]; }
    // Two clean references (straight/180) plus four representative fault profiles.
    constexpr int DiagnosticIndices[]={0,4,5,9,15,13};
    constexpr int DiagnosticCount=6, DiagnosticRepeats=3, DiagnosticTotal=DiagnosticCount*DiagnosticRepeats;
    constexpr const Trial& DiagnosticAt(int i) { return Trials[DiagnosticIndices[((i%DiagnosticCount)*5+i/DiagnosticCount*2)%DiagnosticCount]]; }
    constexpr const Trial& Select(int i,bool diagnostic) { return diagnostic?DiagnosticAt(i):At(i); }
    constexpr double FaultStart=2.5, TurnTime=2.55, ReleaseTime=5.5, TrialSeconds=7.5;
    constexpr bool Moving(double t) { return t<ReleaseTime; }
    constexpr int AngleAt(const Trial& p,double t) { return t<TurnTime?0:p.Angle; }
}
