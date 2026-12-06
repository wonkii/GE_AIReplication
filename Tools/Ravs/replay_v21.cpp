#include "../../Source/GE_AIReplication/LocalRubberband/Mitigation/RavsCore.h"
#include "../../Source/GE_AIReplication/LocalRubberband/RavsFocusedPlan.h"
#include <iostream>
#include <iomanip>
#include <cassert>
#include <map>
int main(int argc,char**argv){using namespace Ravs;
 if(argc==1){
 for(int profile=1;profile<=4;++profile){std::map<std::pair<int,int>,int> counts;for(int k=0;k<RavsFocusedPlan::ProfileTotal(profile);++k)++counts[{RavsFocusedPlan::ProfileCondition(k,profile),RavsFocusedPlan::ProfileMode(k,profile)}];assert(counts.size()==size_t(RavsFocusedPlan::ProfileCount(profile)*RavsFocusedPlan::ProfileModes(profile)));for(auto p:counts)assert(p.second==RavsFocusedPlan::ProfileRepeats(profile));}
 for(bool detail:{false,true}){std::map<std::pair<int,int>,int> counts;for(int k=0;k<RavsFocusedPlan::Total(detail);++k)++counts[{RavsFocusedPlan::Condition(k,detail),RavsFocusedPlan::Mode(k,detail)}];assert(counts.size()==size_t(6*RavsFocusedPlan::Modes(detail)));for(auto p:counts)assert(p.second==RavsFocusedPlan::Repeats(detail));}
 for(int mode=7;mode<=11;++mode)for(double hz:{30.,60.,120.,240.}){Core c;c.s.mode=mode;applyModeTuning(c.s);Input i{};i.dt=1/hz;i.velocity={480,0};i.intent={1,0};c.step(i);
 for(int k=0;k<100;k++){i.native=i.native+i.velocity*i.dt;i.root=i.native;assert(c.step(i).offset.len()==0);}
 for(int k=0;k<int(hz*1.2);k++){i.native=i.native+V{60,35};i.root=i.native;i.rollbacks=1;auto r=c.step(i);assert(std::isfinite(r.offset.len())&&r.offset.len()<=180.00001);}
 assert(c.locked&&c.out.offset.len()==0);i.rollbacks=0;for(int k=0;k<int(hz);k++)c.step(i);assert(!c.locked);
 c.reset();i={};i.dt=1/hz;c.step(i);i.native={300,50};i.root={0,0};i.rollbacks=1;auto r=c.step(i);assert((i.native-i.root+r.offset).len()<=std::max(220.,(i.native-i.root).len())+1e-6);i.rollbacks=0;for(int k=0;k<int(hz*2);k++)c.step(i);assert(c.out.offset.len()==0);
 }std::cout<<"V2.1 core safety and focused plan tests passed (20 mode/rate combinations; 54/180/24/54 balanced trials)\n";return 0;}
 Core c;c.s.mode=std::stoi(argv[1]);applyModeTuning(c.s);if(argc>2)c.s.threshold=std::stod(argv[2]);if(argc>3)c.s.timeScale=std::stod(argv[3]);if(argc>4)c.s.lateralScale=std::stod(argv[4]);if(argc>5)c.s.softStart=std::stod(argv[5]);
 if(argc>6)c.s.adaptiveFloor=std::stod(argv[6]);
 if(argc>7)c.s.smallBudget=std::stod(argv[7]);
 if(argc>8)c.s.severeSoftStart=std::stod(argv[8]);
 if(argc>9)c.s.smallTimeScale=std::stod(argv[9]);
 int trial,last=-1;Input i;std::cout<<std::setprecision(10);while(std::cin>>trial>>i.dt>>i.native.x>>i.native.y>>i.root.x>>i.root.y>>i.velocity.x>>i.velocity.y>>i.intent.x>>i.intent.y>>i.rollbacks){if(last!=trial){c.reset();last=trial;}auto o=c.step(i);std::cout<<o.offset.x<<' '<<o.offset.y<<' '<<o.accepted<<' '<<o.limited<<' '<<o.deadlineHit<<'\n';}}
