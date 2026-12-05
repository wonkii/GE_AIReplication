#include "../../Source/GE_AIReplication/LocalRubberband/LocalRubberbandMatrixPlan.h"
#include <cassert>
#include <cstring>
int main(){using namespace LocalRubberbandMatrixPlan; int counts[Count]={};for(int i=0;i<DiagnosticTotal;++i){auto& p=DiagnosticAt(i);++counts[&p-Trials];assert(p.Seconds==0||FaultStart+p.Seconds>TurnTime);assert(FaultStart+p.Seconds<ReleaseTime);assert(&Select(i,true)==&p);assert(&Select(i,false)==&At(i));}for(int i=0;i<Count;++i){bool included=false;for(int j:DiagnosticIndices)included|=j==i;assert(counts[i]==(included?DiagnosticRepeats:0));}assert(!strcmp(DiagnosticAt(0).Name,"N0_A000"));}
