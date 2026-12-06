#include "../../Source/GE_AIReplication/LocalRubberband/RavsFocusedPlan.h"
#include "../../Source/GE_AIReplication/LocalRubberband/LocalRubberbandMatrixPlan.h"
#include "frozen_v24_plan.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
#include <set>
#include <utility>
using namespace RavsFocusedPlan;
int main(){
 int old=0;
 for(int p=1;p<=12;++p){
  assert(ProfileTotal(p)==FrozenV24Plan::ProfileTotal(p));
  assert(ReferenceMode(p)==FrozenV24Plan::ReferenceMode(p));
  for(int i=0;i<ProfileTotal(p);++i){assert(ProfileCondition(i,p)==FrozenV24Plan::ProfileCondition(i,p));assert(ProfileMode(i,p)==FrozenV24Plan::ProfileMode(i,p));++old;}
 }
 static_assert(ProfileTotal(13)==90);static_assert(ReferenceMode(13)==0);
 const std::set<int> modes={0,10,12,13,14};
 std::map<std::pair<int,int>,int> counts;
 std::map<std::pair<int,int>,std::set<int>> slots;
 std::map<int,std::set<int>> first;
 const int angles[]={180,180,90,180,180,180},tx[]={0,100,100,100,100,100},rx[]={0,0,0,100,0,0};
 const double seconds[]={0,.25,.5,.5,1.,1.2};
 for(int ci=0;ci<6;++ci){int matches=0;for(int i=0;i<LocalRubberbandMatrixPlan::Count;++i){const auto& t=LocalRubberbandMatrixPlan::Select(i,false);if(std::strcmp(t.Name,Conditions[ci])==0){++matches;assert(t.Angle==angles[ci]&&t.Seconds==seconds[ci]&&t.TX==tx[ci]&&t.RX==rx[ci]);}}assert(matches==1);}
 std::cout<<"trial,mode,condition\n";
 for(int b=0;b<18;++b){std::set<int> group;int ci=ProfileCondition(5*b,13);first[ci].insert(ProfileMode(5*b,13));for(int slot=0;slot<5;++slot){int i=5*b+slot,m=ProfileMode(i,13);assert(ProfileCondition(i,13)==ci);group.insert(m);++counts[{m,ci}];slots[{m,ci}].insert(slot);std::cout<<i+1<<','<<m<<','<<Conditions[ci]<<'\n';}assert(group==modes);}
 assert(counts.size()==30);for(auto& x:counts){assert(x.second==3);assert(slots[x.first].size()==3);}for(auto& x:first)assert(x.second.size()==3);
 std::cerr<<"PASS: "<<old<<" old trial slots unchanged; 90 new slots, 30 cells x3; 6 exact matrix conditions; 3 distinct mode positions per cell.\n";
}
