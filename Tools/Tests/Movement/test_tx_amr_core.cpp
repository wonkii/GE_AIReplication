// g++ -std=c++17 -O2 -Wall -Wextra -Werror Tools/Tests/Movement/test_tx_amr_core.cpp -o test_tx_amr_core
#include "../../../Source/GE_AIReplication/Private/Research/OwnerRecovery/MovementRecovery/TxAmrCore.h"
#include <cassert>
#include <iostream>
using namespace TxAmr;
using TxRecovery::XY;
static bool near(double a,double b,double eps=1e-7) { return std::abs(a-b)<eps; }
static XY displacement(int frames,Intent before,Intent after,bool nativeSimulates)
{
    // The same time slots are used in both paths; no second duration is added.
    XY base{},replay{},bv{600,0},rv=bv;
    for(int f=0; f<frames; ++f)
    {
        if(nativeSimulates) base=base+Step(bv,before,600,2048,2048,1./60.);
        replay=replay+Step(rv,after,600,2048,2048,1./60.);
    }
    return replay-base;
}
int main()
{
    Plan p;
    assert(MakePlan(100,40,155,95,p));
    assert(p.firstFrame==101 && p.count==54 && p.firstSequence==41);
    assert(MakePlan(100,40,151,95,p));
    assert(p.firstFrame==101 && p.count==50 && p.firstSequence==45); // partial, not extra time
    assert(MakePlan(100,40,160,95,p));
    assert(p.firstFrame==106 && p.count==54 && p.firstSequence==41); // extra stale slots unchanged
    assert(!MakePlan(100,40,101,95,p));
    assert(!MakePlan(100,40,103,95,p));
    assert(!MakePlan(100,40,104,43,p)); // only 2 missing
    assert(!MakePlan(100,40,240,95,p)); // stale server interval
    assert(!MakePlan(100,40,200,200,p)); // oversized input gap
    assert(!MakePlan(100,95,160,40,p)); // out of order / wrap
    assert(IsReplaceable(40,40) && IsReplaceable(0,40) && !IsReplaceable(41,40) && !IsReplaceable(39,40));
    assert(ValidRange(1,180) && !ValidRange(0,1) && !ValidRange(1,181) && !ValidRange(UINT32_MAX,2));
    Intent i;
    std::uint8_t bytes[]={PackAxis(0.70710678),PackAxis(-0.70710678),0};
    assert(Decode(bytes,i) && Matches(i,{{0.70710678,-0.70710678},false}));
    assert(!Matches(i,{{0.70710678,-0.70710678},true}));
    bytes[0]=255; assert(!Decode(bytes,i));
    bytes[0]=254; bytes[1]=254; assert(!Decode(bytes,i));
    bytes[1]=127; bytes[2]=2; assert(!Decode(bytes,i));
    const Intent forward{{1,0},false}, turn{{0,1},false}, reverse{{-1,0},false}, stop{{0,0},false};
    const XY straight=displacement(54,forward,forward,true);
    assert(near(straight.length(),0)); // native already executed movement, do not duplicate
    const XY lost=displacement(54,forward,forward,false);
    assert(near(lost.x,540) && near(lost.y,0)); // only when server slots were unused
    const XY corner=displacement(54,forward,turn,true);
    assert(corner.x<0 && corner.y>0 && corner.length()<=2*600*.9);
    const XY back=displacement(54,forward,reverse,true);
    assert(back.x<0 && back.length()<=2*600*.9);
    const XY stopped=displacement(54,forward,stop,true);
    assert(stopped.x<0 && stopped.length()<=600*.9);
    // Progressive scheduler: fixed 60Hz, bounded actual speed and acceleration,
    // debt credited from observed displacement relative to throttled live budget.
    int maxFrames=0;
    for (const XY debt0 : {XY{0,-300},XY{300,0},XY{-300,0},XY{100,-100},XY{2,0}})
        for (const XY current : {XY{1,0},XY{0,-1},XY{-1,0},XY{0,0}})
        {
            XY debt=debt0,v{600,0},paid{};
            int frame=0;
            for (;frame<540 && debt.length()>DebtEpsilon;++frame)
            {
                const auto step=PlanStep(v,current,debt,600,2048,2048,1./60.);
                assert(step.velocity.length()<=600.+1e-7);
                assert((step.velocity-v).length()<=2048./60.+1e-7);
                const auto actual=step.velocity*(1./60.);
                paid=paid+actual-step.live*(1./60.);
                debt=Settle(debt,actual,step.live,1./60.);
                v=step.velocity;
            }
            assert(debt.length()<=DebtEpsilon && frame<540);
            assert((debt0-paid-debt).length()<1e-6);
            maxFrames=std::max(maxFrames,frame);
        }
    // Verify no credit for a blocked recovery-only step. Integration aborts if
    // the actual displacement differs from the approved step by >3cm.
    assert(near(Settle({100,0},{0,0},{0,0},1./60.).x,100));
    // Same-direction ahead -> slow instead of negative velocity; when behind,
    // visual-only extra speed can help catch a moving native anchor.
    const auto slowed=ClientVelocity({330,0},{1,0},{-300,0},{600,0},600,2048,2048,1./60.,true);
    assert(slowed.x>=0. && slowed.x<330.);
    const auto catchup=ClientVelocity({600,0},{1,0},{300,0},{600,0},600,2048,2048,1./60.,false);
    assert(catchup.x>600. && catchup.length()<=690.);
    const auto noResidual=ClientVelocity({0,0},{0,0},{0,0},{0,0},600,2048,2048,1./60.,false);
    assert(near(noResidual.length(),0.));
    std::cout << "PASS: 20 progressive cases, speed/acceleration cap, signed debt conservation, blocked-step and display pacing\n";
    std::cout << "Longest synthetic convergence: " << maxFrames << " frames at 60Hz\n";
    std::cout << "PASS: sequence/time bounds, partial replacement, packet validation, and differential planar replay\n";
    std::cout << "Synthetic 54-slot deltas (cm): straight="<<straight.length()<<", unused="<<lost.x
              <<", turn=("<<corner.x<<","<<corner.y<<"), reverse="<<back.x<<", stop="<<stopped.x<<"\n";
    std::cout << "Not an Unreal/Mover/PIE test.\n";
}
