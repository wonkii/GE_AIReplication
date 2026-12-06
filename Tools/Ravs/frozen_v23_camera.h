#pragma once
#include "../../Source/GE_AIReplication/LocalRubberband/Mitigation/RavsCore.h"
// R12: horizontal translation only, independent of character core and camera rotation.
namespace FrozenV23Camera {
using Ravs::V;
struct Settings { double threshold=24., maxOffset=150., settle=.40, maxSpeed=1200.; int recovery=0; };
inline Settings forMode(int mode){return mode==13?Settings{24.,180.,.40,1200.,2}:Settings{};}
struct Input { V display, baseCamera, velocity; double dt=0; bool eligible=false; };
struct Output { V offset, residual, acceptedDelta; bool accepted=false, limited=false; };
struct Core {
 Settings s; Output out; bool ready=false; V prevDisplay,prevBase,prevVelocity;
 V rate,acceleration,p0,p1,p2,p3,p4,p5; double age=0,duration=0;
 void reset(){auto saved=s; *this=Core{};s=saved;}
 void rejectOffset(){out.offset={};rate=acceleration={};age=duration=0;}
 // R13: retain recovery velocity across newly accepted corrections. Quintic
 // replans preserve recovery velocity and acceleration unless a safety clamp intervenes.
 void plan(){
  age=0;duration=std::max(.05,s.settle);
  duration=std::max(duration,1.875*out.offset.len()/std::max(1.,s.maxSpeed));
  p0=out.offset;p1=rate*duration;p2=acceleration*(.5*duration*duration);
  p3=p0*(-10)+p1*(-6)+p2*(-3);p4=p0*15+p1*8+p2*3;p5=p0*(-6)+p1*(-3)-p2;
 }
 void recover(double dt){
  const V before=out.offset,oldRate=rate;
  if(s.recovery==1){
   const double w=4.7438645/std::max(.05,s.settle), q=std::exp(-w*dt);
   const V b=rate+before*w;
   const V target=(before+b*dt)*q;
   const V proposedRate=(rate-b*(w*dt))*q;
   const V move=(target-before).cap(s.maxSpeed*dt);
   out.offset=before+move;rate=(move-(target-before)).len()>1e-8?move*(1/dt):proposedRate;
  }else if(s.recovery==2){
   if(duration<=0)plan();age=std::min(duration,age+dt);const double u=age/duration;
   const V target=p0+p1*u+p2*(u*u)+p3*(u*u*u)+p4*(u*u*u*u)+p5*(u*u*u*u*u);
   const V move=(target-before).cap(s.maxSpeed*dt);out.offset=before+move;
   rate=(p1+p2*(2*u)+p3*(3*u*u)+p4*(4*u*u*u)+p5*(5*u*u*u*u))*(1/duration);
   acceleration=(p2*2+p3*(6*u)+p4*(12*u*u)+p5*(20*u*u*u))*(1/(duration*duration));
   if((move-(target-before)).len()>1e-8){rate=move*(1/dt);acceleration=(rate-oldRate)*(1/dt);plan();}
   else if(age>=duration){rejectOffset();return;}
  }
  const V capped=out.offset.cap(s.maxOffset);
  if((capped-out.offset).len()>1e-8){out.offset=capped;rate=acceleration={};out.limited=true;if(s.recovery==2)plan();}
  if(s.recovery==1)acceleration=(rate-oldRate)*(1/dt);
  if(out.offset.len()<.25 && rate.len()<5.)rejectOffset();
 }
 Output step(Input i){
  out.accepted=out.limited=false;out.residual=out.acceptedDelta={};
  if(!ready||i.dt<=0||i.dt>.15){reset();ready=true;prevDisplay=i.display;prevBase=i.baseCamera;prevVelocity=i.velocity;return out;}
  const V expected=(prevVelocity+i.velocity)*(.5*i.dt);
  const V r=i.display-prevDisplay-expected, c=i.baseCamera-prevBase-expected;
  prevDisplay=i.display;prevBase=i.baseCamera;prevVelocity=i.velocity;out.residual=r;
  // Suppress only the component also present in the unmodified camera translation.
  // Rotation is never filtered. A spring arm that already absorbs a jump need not be corrected again.
  const double n=r.len();
  if(i.eligible&&n>s.threshold){
   const V direction=r*(1/n);
   const double along=std::clamp(c.dot(direction),0.,n);
   if(along>s.threshold){
    const V request=out.offset-direction*along;
    out.offset=request.cap(s.maxOffset);out.accepted=true;out.acceptedDelta=direction*along;
    out.limited=(request-out.offset).len()>1e-6;
    if(s.recovery){if(out.limited){rate=acceleration={};}if(s.recovery==2)plan();}
    return out; // no same-frame decay: preserve continuity as far as the cap permits
   }
  }
  if(s.recovery){if(out.offset.len()>0||rate.len()>0)recover(i.dt);return out;}
  const V decay=out.offset*(1-std::exp(-std::log(20.)*i.dt/std::max(.05,s.settle)));
  out.offset=out.offset-decay.cap(s.maxSpeed*i.dt);
  if(out.offset.len()<.25)out.offset={};
  return out;
 }
};
}
