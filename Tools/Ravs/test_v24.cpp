#include "../../Source/GE_AIReplication/LocalRubberband/Mitigation/RavsCameraCore.h"
#include "../../Source/GE_AIReplication/LocalRubberband/RavsFocusedPlan.h"
#include "frozen_v23_camera.h"
#include <cassert>
#include <random>
#include <iostream>
#include <map>
using namespace RavsCamera;
int main(){
 for(int p=1;p<=12;p++){std::map<std::pair<int,int>,int> n;for(int i=0;i<RavsFocusedPlan::ProfileTotal(p);i++)++n[{RavsFocusedPlan::ProfileCondition(i,p),RavsFocusedPlan::ProfileMode(i,p)}];assert(n.size()==size_t(RavsFocusedPlan::ProfileModes(p)*RavsFocusedPlan::ProfileCount(p)));for(auto k:n)assert(k.second==RavsFocusedPlan::ProfileRepeats(p));assert(RavsFocusedPlan::ProfileModeAt(p,0)==RavsFocusedPlan::ReferenceMode(p));}
 assert(RavsFocusedPlan::ProfileTotal(10)==12&&RavsFocusedPlan::ProfileTotal(11)==24&&RavsFocusedPlan::ProfileTotal(12)==72);
 std::mt19937 gen(14);std::uniform_real_distribution<double>d(-300,300),dt(.004,.034);
 Core c,a,b;c.s=forMode(14);a.s=forMode(12);b.s=forMode(13);FrozenV23Camera::Core olda,oldb;olda.s=FrozenV23Camera::forMode(12);oldb.s=FrozenV23Camera::forMode(13);
 Input i{};int limited=0,checked=0;
 for(int k=0;k<50000;++k){i.dt=dt(gen);i.velocity={d(gen),d(gen)};const V last=i.baseCamera;i.display=i.display+i.velocity*i.dt+(k%7==0?V{d(gen),d(gen)}:V{});i.baseCamera=i.display+V{d(gen)*.03,d(gen)*.03};i.eligible=k%3!=0;
 if(k%233==0){c.reset();a.reset();b.reset();olda.reset();oldb.reset();}
 const bool ready=c.ready;const V before=c.out.offset;auto x=c.step(i);auto y=a.step(i);auto z=b.step(i);auto yo=olda.step({i.display,i.baseCamera,i.velocity,i.dt,i.eligible});auto zo=oldb.step({i.display,i.baseCamera,i.velocity,i.dt,i.eligible});
 assert(y.offset.x==yo.offset.x&&y.offset.y==yo.offset.y&&y.accepted==yo.accepted&&y.limited==yo.limited);assert(z.offset.x==zo.offset.x&&z.offset.y==zo.offset.y&&z.accepted==zo.accepted&&z.limited==zo.limited);
 assert(std::isfinite(x.offset.len())&&std::isfinite(c.rate.len())&&std::isfinite(c.acceleration.len())&&x.offset.len()<=180.00001);
 if(ready&&!x.accepted){const V base=i.baseCamera-last,move=x.offset-before;assert(move.len()<=c.s.maxSpeed*i.dt+1e-6);assert((base+move).len()<=std::max(base.len(),c.s.finalSpeedBudget*i.dt)+1e-6);++checked;limited+=x.budgetLimited;}
 if(k%211==0){c.rejectOffset();a.rejectOffset();b.rejectOffset();olda.rejectOffset();oldb.rejectOffset();assert(c.rate.len()==0&&c.acceleration.len()==0);}}
 assert(limited>0);
 for(double hz:{30.,60.,120.,240.}){Core t;t.s=forMode(14);Input u{};u.dt=1/hz;t.step(u);for(int k=0;k<100;++k){u.velocity={500,0};u.display=u.display+u.velocity*u.dt;u.baseCamera=u.display;assert(t.step(u).offset.len()==0);}u.eligible=true;u.display=u.display+V{150+500/hz,0};u.baseCamera=u.display;assert(t.step(u).accepted);u.eligible=false;for(int k=0;k<int(4*hz);++k){u.display=u.display+u.velocity*u.dt;u.baseCamera=u.display;t.step(u);}assert(t.out.offset.len()==0);}
 Ravs::Core m,n;m.s.mode=10;n.s.mode=14;Ravs::applyModeTuning(m.s);Ravs::applyModeTuning(n.s);Ravs::Input j{};j.dt=1./120;for(int k=0;k<20000;++k){j.native=j.native+V{d(gen),d(gen)};j.root=j.native+V{d(gen),d(gen)};j.velocity={d(gen),d(gen)};j.intent={d(gen),d(gen)};j.rollbacks=k%3==0?2:0;if(k%97==0){m.reset();n.reset();}auto x=m.step(j),y=n.step(j);assert(x.offset.x==y.offset.x&&x.offset.y==y.offset.y&&x.accepted==y.accepted&&x.limited==y.limited&&x.deadlineHit==y.deadlineHit);}
 std::cout<<"PASS profiles 1-12; R12/R13 parity 50000 steps each; R14 bounds 50000 steps, recovery checks "<<checked<<", budget-limited "<<limited<<"; 4 tick rates; R10/R14 parity 20000\n";
}
