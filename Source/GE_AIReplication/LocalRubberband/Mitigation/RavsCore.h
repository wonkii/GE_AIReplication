#pragma once
// Engine-independent, horizontal presentation-only correction. Units: cm, seconds.
#include <cmath>
#include <algorithm>
namespace Ravs {
struct V { double x=0,y=0; V operator+(V b)const{return {x+b.x,y+b.y};} V operator-(V b)const{return {x-b.x,y-b.y};} V operator*(double a)const{return {x*a,y*a};} double len()const{return std::hypot(x,y);} double dot(V b)const{return x*b.x+y*b.y;} V cap(double m)const{double n=len();return n>m&&n>0?*this*(m/n):*this;} };
struct Settings { int mode=5; double threshold=12, maxOffset=180, maxGap=220, timeScale=1, deadline=.65, gate=.12, accel=12000, maxSpeed=1800, softStart=.75, lateralScale=1.0, adaptiveFloor=10, smallBudget=35, severeSoftStart=.98, smallTimeScale=.8; };
// Shared preset logic used by the UE component and the replay harness.
inline void applyModeTuning(Settings& s){
 if(s.mode>=6){s.timeScale=std::clamp(s.timeScale*(s.mode>=10?1.5:1.25),.25,3.);s.accel=std::clamp(s.accel*2.,100.,50000.);}
 if(s.mode>=8)s.lateralScale=s.mode>=10?.5:1.25;
}
struct Input { V native, root, velocity, intent; double dt=0; int rollbacks=0; };
struct Output { V offset, residual, safetyProjection; double targetTime=0, age=0; double effectiveThreshold=0, correctionBudget=0; int events=0; bool accepted=false, limited=false, deadlineHit=false; };
struct Core {
 Settings s; Output out; bool ready=false, active=false, locked=false, episode=false; V prevNative, prevVelocity, rate; double sinceRollback=1e6, elapsed=0;
 double rbMass=0, severity=0, episodeBudget=0; V evidence;
 void reset(){ auto saved=s; *this=Core{}; s=saved; }
 void constrain(V allowed){if((out.offset-allowed).len()>1e-6){out.offset=allowed; rate={};out.limited=true;}}
 // V2 modes keep the old detector and accumulated offset. Soft saturation is
 // applied only to a new request, never repeatedly to an unchanged offset.
 V softCap(V requested, double previous) const {
   const double n=requested.len(), start=s.maxOffset*s.softStart;
   const double anchor=std::max(previous,start), span=s.maxOffset-anchor;
   if(n<=anchor || span<=1e-9) return requested.cap(s.maxOffset);
   return requested*((anchor+span*(1-std::exp(-(n-anchor)/span)))/n);
 }
 Output stepV2(Input i){
   out.accepted=out.limited=out.deadlineHit=false;out.residual={};out.safetyProjection={};
   if(!ready||i.dt<=0||i.dt>.15){reset();ready=true;prevNative=i.native;prevVelocity=i.velocity;return out;}
   const double dt=i.dt;sinceRollback=i.rollbacks>0?0:sinceRollback+dt;
   if(sinceRollback>s.gate){locked=false;if(!active)episode=false;}
   const V expected=(prevVelocity+i.velocity)*(.5*dt), residual=i.native-prevNative-expected;
   prevNative=i.native;prevVelocity=i.velocity;out.residual=residual;
   if(!locked && sinceRollback<=s.gate && residual.len()>std::max(s.threshold,expected.len()*1.25)){
     out.accepted=true;++out.events;if(!episode){elapsed=0;rate={};}episode=active=true;
     const V request=out.offset-residual;
     // Do not compress an already-existing offset for a request that reduces its norm.
     out.offset=request.len()>out.offset.len()?softCap(request,out.offset.len()):request.cap(s.maxOffset);
     out.limited=(request-out.offset).len()>1e-6;
     const double m=out.offset.len();double t=std::clamp(.075+m*.0014,.10,.45);
     if(i.intent.len()>.1&&m>1){const double a=(out.offset*-1).dot(i.intent)/(m*i.intent.len());if(a<0)t*=1-.35*a;}
     out.targetTime=std::clamp(t*s.timeScale,.05,.55);
   }
   if(episode){elapsed+=dt;out.age=elapsed;}
   if(episode&&elapsed>=s.deadline){out.deadlineHit=true;out.offset={};rate={};active=episode=false;locked=true;return out;}
   if(!active)return out;
   const double remain=std::max(dt,s.deadline-elapsed);
   const double base=std::log(20.)/std::max(.05,out.targetTime);
   const double lambda=s.mode>=9?base:std::max(base,std::log(20.)/remain);
   V parallel=out.offset,lateral={};
   if(s.mode>=8&&i.intent.len()>.1){const V d=i.intent*(1/i.intent.len());parallel=d*out.offset.dot(d);lateral=out.offset-parallel;}
   V wanted=parallel*((std::exp(-lambda*dt)-1)/dt)+lateral*((std::exp(-lambda*dt/std::max(.25,s.lateralScale))-1)/dt);
   if(s.mode>=9){
     // Deadline braking reserve: ramp towards a finite-time closure rate before the hard deadline.
     const double reserve=std::min(.25,s.deadline*.5), w=std::clamp(1-remain/reserve,0.,1.);
     const double blend=w*w*(3-2*w);
     wanted=wanted*(1-blend)+out.offset*(-1.5*blend/remain);
   }
   wanted=wanted.cap(s.maxSpeed);rate=rate+(wanted-rate).cap(s.accel*dt);
   // No expanding or overshooting error during decay. Safety outranks smoothness.
   V next=out.offset+rate*dt;
   if(s.mode<9){ // identical fallback to R6 for isolated R7/R8 comparison
     if(rate.dot(out.offset)>=0){rate={};next=out.offset;}
     if(next.dot(out.offset)<=0||next.len()>out.offset.len()){next=out.offset*std::exp(-lambda*dt);if(next.len()>out.offset.len())next={};rate={};}
   } else {
     if(next.dot(out.offset)<=0){next={};rate={};}
     else if(next.len()>out.offset.len()){next=out.offset;rate={};}
   }
   out.offset=next;
   const V gap=i.native-i.root;const double budget=std::max(s.maxGap,gap.len());
   const V total=gap+out.offset;
   if(total.len()>budget+1e-6){const V before=out.offset;out.offset=(total.cap(budget)-gap).cap(s.maxOffset);out.safetyProjection=out.offset-before;out.limited=true;rate={};}
   if(out.offset.len()<.5){out.offset={};rate={};active=false;}
   return out;
 }
 Output stepV21(Input i){
   out.accepted=out.limited=out.deadlineHit=false;out.residual={};out.safetyProjection={};
   if(!ready||i.dt<=0||i.dt>.15){reset();ready=true;prevNative=i.native;prevVelocity=i.velocity;return out;}
   const double dt=i.dt;sinceRollback=i.rollbacks>0?0:sinceRollback+dt;
   if(sinceRollback>s.gate){locked=false;if(!active){episode=false;severity=episodeBudget=0;evidence={};}}
   rbMass=rbMass*std::exp(-dt/.10)+std::max(0,i.rollbacks);
   const V expected=(prevVelocity+i.velocity)*(.5*dt), residual=i.native-prevNative-expected;
   prevNative=i.native;prevVelocity=i.velocity;out.residual=residual;
   // Evidence uses only past/current samples and a rollback gate; no scenario labels.
   const double r=residual.len();
   const double coherence=(evidence.len()>1. && r>1.)?std::max(0.,residual.dot(evidence)/(r*evidence.len())):0.;
   evidence=evidence*std::exp(-dt/.06)+(sinceRollback<=s.gate?residual:V{});
   const double confidence=std::clamp((rbMass-1.)/3.+.25*coherence,0.,1.);
   const double floor=std::min(s.threshold,s.adaptiveFloor);
   const double threshold=std::max(s.threshold+(floor-s.threshold)*confidence,expected.len()*1.25);
   out.effectiveThreshold=threshold;
   if(!locked && sinceRollback<=s.gate && r>threshold){
     out.accepted=true;++out.events;if(!episode){elapsed=0;rate={};severity=episodeBudget=0;}episode=active=true;
     // Estimate episode severity from native gap and correction demand, not configured loss duration.
     severity=std::max(severity,std::max((i.native-i.root).len(),r*1.5));
     const double w=std::clamp((severity-30.)/100.,0.,1.);
     const double blend=w*w*(3.-2.*w);
     const double small=std::min(s.smallBudget,s.maxOffset);
     episodeBudget=std::max(episodeBudget,small+(s.maxOffset-small)*blend);
     const V request=out.offset-residual;
     // High-severity recovery keeps more of the remaining headroom; hard safety stays intact.
     const double startRatio=s.softStart+(s.severeSoftStart-s.softStart)*blend;
     const double n=request.len(), anchor=std::max(out.offset.len(),episodeBudget*startRatio), span=episodeBudget-anchor;
     out.offset=(n>anchor&&span>1e-9)?request*((anchor+span*(1-std::exp(-(n-anchor)/span)))/n):request.cap(episodeBudget);
     out.limited=(request-out.offset).len()>1e-6;
     const double m=out.offset.len();double t=std::clamp(.075+m*.0014,.10,.45);
     if(i.intent.len()>.1&&m>1){const double a=(out.offset*-1).dot(i.intent)/(m*i.intent.len());if(a<0)t*=1-.35*a;}
     out.targetTime=std::clamp(t*s.timeScale*(s.smallTimeScale+(1-s.smallTimeScale)*blend),.05,.55);
   }
   out.correctionBudget=episodeBudget;
   if(episode){elapsed+=dt;out.age=elapsed;}
   if(episode&&elapsed>=s.deadline){out.deadlineHit=true;out.offset={};rate={};active=episode=false;locked=true;return out;}
   if(!active)return out;
   const double remain=std::max(dt,s.deadline-elapsed);
   const double base=std::log(20.)/std::max(.05,out.targetTime);
   const double lambda=s.mode>=9?base:std::max(base,std::log(20.)/remain);
   V parallel=out.offset,lateral={};
   if(s.mode>=8&&i.intent.len()>.1){const V d=i.intent*(1/i.intent.len());parallel=d*out.offset.dot(d);lateral=out.offset-parallel;}
   V wanted=parallel*((std::exp(-lambda*dt)-1)/dt)+lateral*((std::exp(-lambda*dt/std::max(.25,s.lateralScale))-1)/dt);
   if(s.mode>=9){
     // Deadline braking reserve: ramp towards a finite-time closure rate before the hard deadline.
     const double reserve=std::min(s.deadline*.85,std::max(.25, 2*std::sqrt(out.offset.len()/s.accel)+out.offset.len()/s.maxSpeed)), w=std::clamp(1-remain/reserve,0.,1.);
     const double blend=w*w*(3-2*w);
     wanted=wanted*(1-blend)+out.offset*(-1.5*blend/remain);
   }
   wanted=wanted.cap(s.maxSpeed);rate=rate+(wanted-rate).cap(s.accel*dt);
   // No expanding or overshooting error during decay. Safety outranks smoothness.
   V next=out.offset+rate*dt;
   if(next.dot(out.offset)<=0){next={};rate={};}
   else if(next.len()>out.offset.len()){next=out.offset;rate={};}
   out.offset=next;
   const V gap=i.native-i.root;const double budget=std::max(s.maxGap,gap.len());
   const V total=gap+out.offset;
   if(total.len()>budget+1e-6){out.offset=(total.cap(budget)-gap).cap(episodeBudget);out.limited=true;rate={};}
   if(out.offset.len()<.5){out.offset={};rate={};active=false;}
   return out;
 }
 Output step(Input i){
  if(s.mode==11)return stepV21(i);
  if(s.mode>=7)return stepV2(i);
  out.accepted=out.limited=out.deadlineHit=false; out.residual={};
  if(!ready||i.dt<=0||i.dt>.15||s.mode==0){reset();ready=true;prevNative=i.native;prevVelocity=i.velocity;return out;}
  const double dt=i.dt; sinceRollback=i.rollbacks>0?0:sinceRollback+dt;
  if(sinceRollback>s.gate){locked=false;if(!active)episode=false;}
  V expected=(prevVelocity+i.velocity)*(.5*dt); V residual=i.native-prevNative-expected;
  prevNative=i.native;prevVelocity=i.velocity;out.residual=residual;
  // A rollback marks a short eligibility window, not a correction magnitude.
  // Ignore normal frame quantization/noise; do not filter all locomotion.
  const double threshold=std::max(s.threshold,expected.len()*1.25);
  if(!locked && sinceRollback<=s.gate && residual.len()>threshold){
   out.accepted=true; ++out.events;
   if(!episode||s.mode<3){elapsed=0;rate={};}
   episode=true;
   active=true; out.offset=(s.mode>=3?out.offset:V{})-residual;
   double m=out.offset.len();
   double t=s.mode>=2?std::clamp(.075+m*.0014,.10,.45):.15;
   if(s.mode>=4 && i.intent.len()>.1 && m>1){double alignment=(out.offset*-1).dot(i.intent)/(m*i.intent.len()); if(alignment<0)t*=1-.35*alignment;}
   out.targetTime=std::clamp(t*s.timeScale,.05,.55);
  }
  if(episode){elapsed+=dt;out.age=elapsed;}
  if(episode && elapsed>=s.deadline){out.offset={};rate={};active=false;episode=false;locked=true;out.deadlineHit=true;}
  if(active){
   V before=out.offset;
   out.offset=out.offset.cap(s.maxOffset); if((before-out.offset).len()>1e-6){out.limited=true;rate={};}
   {
    const double remain=std::max(dt,s.deadline-elapsed);
    const double lambda=std::max(std::log(20.)/std::max(.05,out.targetTime),std::log(20.)/remain);
    V wanted=out.offset*((std::exp(-lambda*dt)-1)/dt);
    if(s.mode>=5){wanted=wanted.cap(s.maxSpeed);rate=rate+(wanted-rate).cap(s.accel*dt); if(rate.dot(out.offset)>=0) rate={};}
    else rate=wanted;
    V next=out.offset+rate*dt;
    if(next.dot(out.offset)<=0||next.len()>out.offset.len()) {next=out.offset*std::exp(-lambda*dt);if(next.len()>out.offset.len())next={};rate={};}
    out.offset=next;
   }
   // Do not add to a native gap beyond the budget. Native gaps themselves are untouched.
   V nativeGap=i.native-i.root; double budget=std::max(s.maxGap,nativeGap.len());
   V total=nativeGap+out.offset;
   if(total.len()>budget+1e-6){out.offset=total.cap(budget)-nativeGap;out.offset=out.offset.cap(s.maxOffset);out.limited=true;rate={};}
   if(out.offset.len()<.5){out.offset={};rate={};active=false;}
  }
  return out;
 }
};
}
