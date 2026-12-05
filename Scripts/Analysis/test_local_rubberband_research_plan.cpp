#include "../../Source/GE_AIReplication/LocalRubberband/LocalRubberbandResearchPlan.h"
#include <cassert>
int main(){using namespace LocalRubberbandResearchPlan; int seen[Count]={}; for(int i=0;i<Total;++i){++seen[Index(i)];assert(At(i).OutMin<=At(i).OutMax);assert(At(i).InMin<=At(i).InMax);} for(int n:seen)assert(n==3);assert(Index(0)==0&&Index(9)==8&&Index(18)==0);}
