#include "../../Source/GE_AIReplication/LocalRubberband/Mitigation/RavsCameraCore.h"
#include "../../Source/GE_AIReplication/LocalRubberband/RavsFocusedPlan.h"
#include <iostream>
#include <iomanip>
#include <cassert>
#include <map>
#include <random>
int main(int argc,char** argv){using namespace Ravs;using namespace RavsCamera;
 if(argc==1){
  for(int p=1;p<=6;++p){std::map<std::pair<int,int>,int> n;for(int k=0;k<RavsFocusedPlan::ProfileTotal(p);++k)++n[{RavsFocusedPlan::ProfileCondition(k,p),RavsFocusedPlan::ProfileMode(k,p)}];assert(n.size()==size_t(RavsFocusedPlan::ProfileCount(p)*RavsFocusedPlan::ProfileModes(p)));for(auto e:n)assert(e.second==RavsFocusedPlan::ProfileRepeats(p));}
  for(double hz:{30.,60.,120.,240.}){
   RavsCamera::Core c;RavsCamera::Input i{};i.dt=1/hz;i.velocity={500,0};c.step(i);
   for(int k=0;k<100;++k){i.display=i.display+i.velocity*i.dt;i.baseCamera=i.display;assert(c.step(i).offset.len()==0);}
   i.eligible=true;i.display=i.display+i.velocity*i.dt+V{132,0};i.baseCamera=i.display;auto o=c.step(i);assert(o.accepted&&std::abs(o.offset.x+132)<1e-6);
   i.eligible=false;for(int k=0;k<int(2*hz);++k){i.display=i.display+i.velocity*i.dt;i.baseCamera=i.display;o=c.step(i);assert(o.offset.len()<=150.000001);}assert(o.offset.len()==0);
   i.eligible=true;i.display=i.display+V{350,0};i.baseCamera=i.display;o=c.step(i);assert(o.limited&&o.offset.len()<=150.000001);c.rejectOffset();assert(c.out.offset.len()==0);
   // Base camera already stabilized, no additional compensation.
   c.reset();i={};i.dt=1/hz;c.step(i);i.eligible=true;i.display={100,0};assert(!c.step(i).accepted);
  }
  Ravs::Core a,b;a.s.mode=10;b.s.mode=12;applyModeTuning(a.s);applyModeTuning(b.s);std::mt19937 g(12);std::uniform_real_distribution<double> d(-160,160);Ravs::Input i{};i.dt=1./120;
  for(int k=0;k<20000;++k){i.native=i.native+V{d(g),d(g)};i.root=i.native+V{d(g),d(g)};i.velocity={d(g),d(g)};i.intent={d(g),d(g)};i.rollbacks=k%3==0?2:0;if(k%97==0){a.reset();b.reset();}auto x=a.step(i),y=b.step(i);assert(x.offset.x==y.offset.x&&x.offset.y==y.offset.y&&x.accepted==y.accepted&&x.limited==y.limited&&x.deadlineHit==y.deadlineHit&&x.safetyProjection.x==y.safetyProjection.x&&x.safetyProjection.y==y.safetyProjection.y);}
  std::cout<<"PASS: 6 plans; 4 camera rates; R10/R12 character parity 20000 steps\n";return 0;
 }
 RavsCamera::Core c;if(argc>1)c.s.threshold=std::stod(argv[1]);if(argc>2)c.s.maxOffset=std::stod(argv[2]);if(argc>3)c.s.settle=std::stod(argv[3]);
 int trial,last=-1,eligible;RavsCamera::Input i;std::cout<<std::setprecision(12);while(std::cin>>trial>>i.dt>>i.display.x>>i.display.y>>i.baseCamera.x>>i.baseCamera.y>>i.velocity.x>>i.velocity.y>>eligible){if(last!=trial){c.reset();last=trial;}i.eligible=eligible!=0;auto o=c.step(i);std::cout<<o.offset.x<<' '<<o.offset.y<<' '<<o.accepted<<' '<<o.limited<<'\n';}
}
