#include "../../Source/GE_AIReplication/LocalRubberband/LocalRubberbandMatrixPlan.h"
#include <cassert>
int main(){using namespace LocalRubberbandMatrixPlan; int n[Count]={};for(int i=0;i<Total;++i){++n[Index(i)];auto& p=At(i);assert(AngleAt(p,2.54)==0);assert(AngleAt(p,2.55)==p.Angle);assert(p.Seconds==0||FaultStart+p.Seconds>TurnTime);assert(FaultStart+p.Seconds<ReleaseTime);assert(Moving(5.49)&&!Moving(5.5));}for(auto x:n)assert(x==Repeats);}
