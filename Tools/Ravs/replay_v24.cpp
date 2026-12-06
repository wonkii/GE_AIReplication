#include "../../Source/GE_AIReplication/LocalRubberband/Mitigation/RavsCameraCore.h"
#include "../../Source/GE_AIReplication/LocalRubberband/RavsFocusedPlan.h"
#include <iostream>
#include <iomanip>
#include <vector>
#include <map>
#include <cassert>
#include <random>
using namespace RavsCamera;
struct Sample{Input i; double t;};
double p99(std::vector<double>& x){if(x.empty())return 0;std::sort(x.begin(),x.end());double a=.99*(x.size()-1);size_t k=size_t(a);return x[k]+(a-k)*(x[std::min(k+1,x.size()-1)]-x[k]);}
int main(int argc,char** argv){
 if(argc==1){for(int p=1;p<=9;++p){std::map<std::pair<int,int>,int> n;for(int k=0;k<RavsFocusedPlan::ProfileTotal(p);++k)++n[{RavsFocusedPlan::ProfileCondition(k,p),RavsFocusedPlan::ProfileMode(k,p)}];assert(n.size()==size_t(RavsFocusedPlan::ProfileCount(p)*RavsFocusedPlan::ProfileModes(p)));for(auto e:n)assert(e.second==RavsFocusedPlan::ProfileRepeats(p));}assert(RavsFocusedPlan::ProfileTotal(7)==12);assert(RavsFocusedPlan::ProfileTotal(8)==24);assert(RavsFocusedPlan::ProfileTotal(9)==54);
 for(int rec=0;rec<=2;++rec)for(double hz:{30.,60.,120.,240.}){Core c;c.s.recovery=rec;Input i{};i.dt=1/hz;c.step(i);for(int k=0;k<100;++k){i.display=i.display+V{500/hz,0};i.baseCamera=i.display;i.velocity={500,0};assert(c.step(i).offset.len()==0);}i.eligible=true;i.display=i.display+V{132+500/hz,0};i.baseCamera=i.display;assert(c.step(i).accepted);i.eligible=false;for(int k=0;k<int(4*hz);++k){auto before=c.out.offset;i.display=i.display+V{500/hz,0};i.baseCamera=i.display;auto o=c.step(i);assert(std::isfinite(o.offset.len())&&o.offset.len()<=150.00001);assert((o.offset-before).len()<=c.s.maxSpeed*i.dt+.251);}assert(c.out.offset.len()==0);i.eligible=true;i.display=i.display+V{350,0};i.baseCamera=i.display;assert(c.step(i).limited);c.rejectOffset();assert(c.out.offset.len()==0&&c.rate.len()==0);}
 Ravs::Core a,b;a.s.mode=10;b.s.mode=13;Ravs::applyModeTuning(a.s);Ravs::applyModeTuning(b.s);std::mt19937 gen(13);std::uniform_real_distribution<double>d(-160,160);Ravs::Input i{};i.dt=1./120;for(int k=0;k<20000;++k){i.native=i.native+V{d(gen),d(gen)};i.root=i.native+V{d(gen),d(gen)};i.velocity={d(gen),d(gen)};i.intent={d(gen),d(gen)};i.rollbacks=k%3==0?2:0;if(k%97==0){a.reset();b.reset();}auto x=a.step(i),y=b.step(i);assert(x.offset.x==y.offset.x&&x.offset.y==y.offset.y&&x.accepted==y.accepted&&x.limited==y.limited&&x.deadlineHit==y.deadlineHit);}
 std::cout<<"PASS plans 1-9; 3 recovery types x 4 rates; R10/R13 parity 20000\n";return 0;}
 std::map<int,std::vector<Sample>> trials;int id,eligible;Sample s;while(std::cin>>id>>s.t>>s.i.dt>>s.i.display.x>>s.i.display.y>>s.i.baseCamera.x>>s.i.baseCamera.y>>s.i.velocity.x>>s.i.velocity.y>>eligible){s.i.eligible=eligible;trials[id].push_back(s);}
 std::cout<<std::setprecision(12)<<"recovery,threshold,cap,settle,max_speed,budget,replan_accel,trial,peak,speed,accel,jerk,offset,mean_offset,final_offset,active_s,accepted,limited,budget_limited\n";
 std::vector<Settings> presets={{24.,150.,.4,1200.,0},{24.,180.,.4,1200.,0},{24.,150.,.4,1200.,2},{24.,180.,.4,1200.,2}};
 for(double budget:{1000.,1200.,1400.,1600.,1800.,2000.})for(double t:{.35,.4,.5,.6})for(double accel:{2000.,6000.,12000.})for(double ms:{800.,1200.})presets.push_back({24.,180.,t,ms,3,budget,accel});
 for(auto settings:presets)for(auto& [trial,samples]:trials){Core c;c.s=settings;const auto [th,cap,t,ms,rec,budget,accel]=settings;V pp,pv,pa;double peak=0,maxoff=0,area=0,active=0;int ac=0,lim=0,blim=0,k=0;bool prev=false,prev2=false;std::vector<double> speeds,accels,jerks;for(auto& s:samples){auto o=c.step(s.i);V p=s.i.baseCamera+o.offset;double dt=std::max(1e-6,s.i.dt);V v=k?(p-pp)*(1/dt):V{},a=(v-pv)*(1/dt),j=(a-pa)*(1/dt);bool ok=k&&s.t>=2.4&&s.t<=5.5&&s.i.dt>0&&s.i.dt<.05;if(ok){peak=std::max(peak,(p-pp).len());speeds.push_back(v.len());if(prev)accels.push_back(a.len());if(prev&&prev2)jerks.push_back(j.len());}pp=p;pv=v;pa=a;prev2=prev;prev=ok;++k;maxoff=std::max(maxoff,o.offset.len());area+=o.offset.len()*dt;active+=o.offset.len()>.25?dt:0;ac+=o.accepted;lim+=o.limited;blim+=o.budgetLimited;}std::cout<<rec<<','<<th<<','<<cap<<','<<t<<','<<ms<<','<<budget<<','<<accel<<','<<trial<<','<<peak<<','<<p99(speeds)<<','<<p99(accels)<<','<<p99(jerks)<<','<<maxoff<<','<<area/std::max(.01,samples.back().t)<<','<<c.out.offset.len()<<','<<active<<','<<ac<<','<<lim<<','<<blim<<'\n';}
}
