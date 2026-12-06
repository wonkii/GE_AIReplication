#include "../../Source/GE_AIReplication/LocalRubberband/Mitigation/RavsCameraCore.h"
// Frozen R12 core for regression checks.
namespace OldCamera {

using Ravs::V;
struct Settings { double threshold=24., maxOffset=150., settle=.40, maxSpeed=1200.; };
struct Input { V display, baseCamera, velocity; double dt=0; bool eligible=false; };
struct Output { V offset, residual, acceptedDelta; bool accepted=false, limited=false; };
struct Core {
 Settings s; Output out; bool ready=false; V prevDisplay,prevBase,prevVelocity;
 void reset(){auto saved=s; *this=Core{};s=saved;}
 void rejectOffset(){out.offset={};}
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
    return out; // no same-frame decay: preserve continuity as far as the cap permits
   }
  }
  const V decay=out.offset*(1-std::exp(-std::log(20.)*i.dt/std::max(.05,s.settle)));
  out.offset=out.offset-decay.cap(s.maxSpeed*i.dt);
  if(out.offset.len()<.25)out.offset={};
  return out;
 }
};
}

#include <cassert>
#include <random>
#include <iostream>
int main(){std::mt19937 g(13);std::uniform_real_distribution<double>d(-300,300),dt(.004,.034);RavsCamera::Core a,b;b.s=RavsCamera::forMode(13);OldCamera::Core old;RavsCamera::Input i;for(int k=0;k<50000;++k){i.dt=dt(g);i.velocity={d(g),d(g)};i.display=i.display+i.velocity*i.dt+(k%7==0?Ravs::V{d(g),d(g)}:Ravs::V{});i.baseCamera=i.display;i.eligible=k%3!=0;if(k%233==0){a.reset();old.reset();b.reset();}auto x=a.step(i);auto y=old.step({i.display,i.baseCamera,i.velocity,i.dt,i.eligible});assert(x.offset.x==y.offset.x&&x.offset.y==y.offset.y&&x.accepted==y.accepted&&x.limited==y.limited);auto z=b.step(i);assert(std::isfinite(z.offset.len())&&std::isfinite(b.rate.len())&&std::isfinite(b.acceleration.len())&&z.offset.len()<=180.00001);if(k%211==0){a.rejectOffset();old.rejectOffset();b.rejectOffset();assert(b.rate.len()==0&&b.acceleration.len()==0);}}std::cout<<"PASS R12 exact output and R13 finite bounded 50000 variable-dt steps\n";}
