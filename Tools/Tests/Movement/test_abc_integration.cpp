// g++ -std=c++17 -O2 -Wall -Wextra -Werror Tools/Tests/Movement/test_abc_integration.cpp -o test_abc_integration
#include "../../../Source/GE_AIReplication/Private/Research/Integration/Mover/ABCIntegrationCore.h"
#include "../../../Source/GE_AIReplication/Private/Research/OwnerRecovery/MovementRecovery/TxAmrCore.h"
#include <cassert>
#include <iostream>
using namespace ABCIntegration;
using TxRecovery::XY;
static bool near(double a,double b,double eps=1e-7) { return std::abs(a-b)<eps; }
int main()
{
    // A: state change is reflected in every subsequent native movement intent.
    const XY run=MoveIntent({1,1},false), walk=MoveIntent({1,1},true);
    assert(near(run.length(),1.)); assert(near(walk.length(),350./650.));
    assert(near(MoveIntent({.5,0},true).x,.5*WalkFraction));
    assert(near(MoveIntent({},true).length(),0.));
    assert(near(MoveIntent({1,0},false).x,1.)); // release on next move
    // B: actual scaled native intent survives the existing 3-byte history codec.
    std::uint8_t packed[]={TxAmr::PackAxis(walk.x),TxAmr::PackAxis(walk.y),0};
    TxAmr::Intent decoded; assert(TxAmr::Decode(packed,decoded));
    assert(TxAmr::Matches(decoded,{walk,false}));
    assert(!TxAmr::Matches(decoded,{run,false}));
    XY v{}; for(int i=0;i<120;++i) TxAmr::Step(v,decoded,650,2048,2048,1./60.);
    assert(std::abs(v.length()-350.)<5.);
    const auto step=TxAmr::PlanStep(v,walk,{400,0},650,2048,2048,1./60.);
    assert(step.velocity.length()<=650.+1e-7);
    // C: reproduce the same gain and clamp, not the original CMC algorithm.
    assert(near(SmoothTime(0.,true),.06)); assert(near(SmoothTime(.010,true),.06));
    assert(near(SmoothTime(.020,true),.136)); assert(near(SmoothTime(.100,true),.25));
    assert(near(SmoothTime(.100,false),.06));
    Filter fixed,adaptive;
    fixed.Update({},.016,.06,true); adaptive.Update({},.016,.25,true);
    const auto f=fixed.Update({30,0},.016,.06,true);
    const auto a=adaptive.Update({30,0},.016,.25,true);
    assert(a.x>0. && a.x<f.x && f.x<30.);
    for(int i=0;i<240;++i) adaptive.Update({30,0},.016,.25,true);
    assert(near(adaptive.Display.x,30.,.001));
    for(int i=1;i<100;++i) {
        const XY n{30.+i*20.,0}; const auto d=adaptive.Update(n,.016,.25,true);
        assert((n-d).length()<=MaxOffsetCm+1e-7);
    }
    assert(near(adaptive.Update({9000,0},.016,.25,true).x,9000.)); // teleport
    assert(near(adaptive.Update({9001,0},.2,.25,true).x,9001.)); // hitch
    assert(near(adaptive.Update({9002,0},.016,.25,false).x,9002.)); // native
    adaptive.Reset(); assert(near(adaptive.Update({9003,0},.016,.25,true).x,9003.));
    std::cout << "ABC input/history/filter: PASS\n";
}
