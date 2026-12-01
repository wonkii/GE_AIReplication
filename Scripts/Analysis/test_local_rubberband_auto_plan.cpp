// Offline timing test, not an Unreal runtime test.
#include "../../Source/GE_AIReplication/LocalRubberband/LocalRubberbandAutoPlan.h"
#include <cassert>
int main()
{
    using namespace LocalRubberbandAutoPlan;
    static_assert(TrialSeconds==20.0 && FaultCount==3);
    static_assert(InputAt(-1)==0 && InputAt(20)==0);
    for (int i=0;i<CycleCount;++i)
    {
        double t=i*CycleSeconds;
        assert(InputAt(t)==1 && InputAt(t+1.999)==1);
        assert(InputAt(t+2)==-1 && InputAt(t+3.999)==-1);
        assert(InputAt(t+4)==0 && InputAt(t+4.999)==0);
    }
    for (int i=0;i<FaultCount;++i)
    {
        assert(FaultTime(i)==6.5+5*i);
        assert(InputAt(FaultTime(i))==1);
        assert(InputAt(FaultTime(i)+FaultDuration)==-1);
        assert(FaultTime(i)+FaultDuration<TrialSeconds);
    }
    // All modes call the same policy with the same relative trial clock.
    double last=-1;
    for(int i=0;i<FaultCount;++i) { assert(FaultTime(i)>last); last=FaultTime(i)+FaultDuration; }
}
