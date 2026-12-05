#include "../../Source/GE_AIReplication/LocalRubberband/Mitigation/RavsCore.h"
#include <iostream>
#include <iomanip>
#include <cassert>
int main(int argc,char**argv){
 using namespace Ravs;
 if(argc==1){
  Core c;c.s.mode=5;Input i{};i.dt=1./60; c.step(i);i.native={100,0};i.root=i.native;i.rollbacks=1;auto o=c.step(i);assert(o.accepted&&o.offset.x<0&&o.offset.len()<=180);i.rollbacks=0;for(int k=0;k<60;k++)c.step(i);assert(c.out.offset.len()==0);c.reset();i={};i.dt=1./60;c.step(i);i.native={100,0};i.root=i.native;assert(!c.step(i).accepted);c.reset();i={};i.dt=1./60;c.step(i);i.native={500,0};i.root=i.native;i.rollbacks=1;assert(c.step(i).offset.len()<=180);
  for(double hz:{30.,60.,120.,240.}){
    c.reset();i={};i.dt=1/hz;i.velocity={480,0};i.intent={1,0};c.step(i);
    for(int k=0;k<100;k++){i.native=i.native+i.velocity*i.dt;i.root=i.native;i.rollbacks=0;assert(c.step(i).offset.len()==0);}
    for(int k=0;k<int(hz*1.2);k++){i.native=i.native+V{60,0};i.root=i.native;i.rollbacks=1;auto r=c.step(i);assert(r.offset.len()<=180.00001);}
    assert(c.locked);assert(c.out.offset.len()==0);i.rollbacks=0;for(int k=0;k<int(hz);k++)c.step(i);assert(!c.locked);
  }
  std::cout<<"core tests passed\n";return 0;
 }
 Core c;c.s.mode=std::stoi(argv[1]);if(argc>2)c.s.maxOffset=std::stod(argv[2]);if(argc>3)c.s.timeScale=std::stod(argv[3]);if(argc>4)c.s.threshold=std::stod(argv[4]);if(argc>5)c.s.accel=std::stod(argv[5]);
 int trial,last=-1; Input i; std::cout<<std::setprecision(12);
 while(std::cin>>trial>>i.dt>>i.native.x>>i.native.y>>i.root.x>>i.root.y>>i.velocity.x>>i.velocity.y>>i.intent.x>>i.intent.y>>i.rollbacks){if(last!=trial){c.reset();last=trial;}auto o=c.step(i);std::cout<<o.offset.x<<' '<<o.offset.y<<' '<<o.accepted<<' '<<o.limited<<' '<<o.deadlineHit<<' '<<o.age<<' '<<o.targetTime<<'\n';}
}
