#pragma once
// Engine-independent, horizontal presentation-only correction. Units: cm, seconds.
#include <cmath>
#include <algorithm>
namespace Ravs {
struct V { double x=0,y=0; V operator+(V b)const{return {x+b.x,y+b.y};} V operator-(V b)const{return {x-b.x,y-b.y};} V operator*(double a)const{return {x*a,y*a};} double len()const{return std::hypot(x,y);} double dot(V b)const{return x*b.x+y*b.y;} V cap(double m)const{double n=len();return n>m&&n>0?*this*(m/n):*this;} };
struct Settings { int mode=5; double threshold=12, maxOffset=180, maxGap=220, timeScale=1, deadline=.65, gate=.12, accel=12000, maxSpeed=1800; };
struct Input { V native, root, velocity, intent; double dt=0; int rollbacks=0; };
struct Output { V offset, residual; double targetTime=0, age=0; int events=0; bool accepted=false, limited=false, deadlineHit=false; };
struct Core {
 Settings s; Output out; bool ready=false, active=false, locked=false, episode=false; V prevNative, prevVelocity, rate; double sinceRollback=1e6, elapsed=0;
 void reset(){ auto saved=s; *this=Core{}; s=saved; }
 void constrain(V allowed){if((out.offset-allowed).len()>1e-6){out.offset=allowed; rate={};out.limited=true;}}
 Output step(Input i){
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
