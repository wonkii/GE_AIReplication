#include "../../../Source/GE_AIReplication/Private/Research/OwnerRecovery/Experiments/TxCheckpointPlan.h"
#include <cassert>
#include <iostream>
int main() {
    for(int repeats:{1,3}) for(int workers=1;workers<=18;++workers) {
        int counts[252]={}; const int n=84*repeats;
        for(int w=0;w<workers;++w) for(int i=TxCheckpoint::Next(0,w,workers,repeats);i<n;i=TxCheckpoint::Next(i+1,w,workers,repeats)) {
            ++counts[i]; auto c=TxCheckpoint::Get(i),p=TxCheckpoint::Get(i^1);
            assert(c.id==i && c.pattern==p.pattern && c.condition==p.condition && c.repeat==p.repeat && c.loss==p.loss);
            assert(i/6%workers==w && c.pattern>=0 && c.pattern<14 && c.repeat<repeats);
        }
        for(int i=0;i<n;++i) assert(counts[i]==1);
    }
    assert(TxCheckpoint::Get(70).pattern==11 && TxCheckpoint::Get(70).loss==1.2);
    assert(TxCheckpoint::Next(0,0,1,1,35)==70 && TxCheckpoint::Next(71,0,1,1,35)==71 && TxCheckpoint::Next(72,0,1,1,35)==84);
    assert(TxCheckpoint::Lead(true,0,0)==15. && TxCheckpoint::Lead(true,1,0)==1.);
    assert(TxCheckpoint::Lead(true,70,70)==15. && TxCheckpoint::Lead(true,71,70)==1.);
    assert(TxCheckpoint::Lead(false,0,0)==1. && TxCheckpoint::VisualHold(true)==0. && TxCheckpoint::VisualHold(false)==3.);
    const TxTest::Input w{1,0},d{0,1},s{-1,0},a{0,-1},z{0,0};
    const TxTest::Input seq[7][4]={{z,z,z,z},{w,w,w,w},{w,d,d,d},{w,s,s,s},{w,d,s,s},{w,d,s,a},{w,z,z,z}};
    const int nkeys[]={1,1,2,2,3,4,2};
    for(int p=0;p<14;++p) for(double window:{.25,1.2}) {
        auto check=[&](double t,TxTest::Input expected){ auto q=TxCheckpoint::Intent(p,t,2.,window); assert(q.x==expected.x&&q.y==expected.y); };
        check(-.1,z); check(1.,p>=7?w:z);
        for(int k=0;k<nkeys[p%7];++k) check(2.+window*(k+.5)/nkeys[p%7],seq[p%7][k]);
        check(4.,seq[p%7][nkeys[p%7]-1]); check(4.5,z);
        auto manual=TxCheckpoint::Intent(p,9.99,2.,window,true); auto last=seq[p%7][nkeys[p%7]-1];
        assert(manual.x==last.x && manual.y==last.y);
        manual=TxCheckpoint::Intent(p,10.,2.,window,true); assert(manual.x==0 && manual.y==0);
    }
    TxCheckpoint::StableGate g;
    assert(!g.Update(9.99,true));
    for(int i=0;i<20;++i) assert(!g.Update(10.+i*.05,true));
    assert(g.Update(11.,true));
    assert(!g.Update(11.05,false));
    assert(!g.Update(11.1,true));
    assert(!g.Update(11.4,true)); // a sample gap restarts the hold
    for(int i=1;i<20;++i) assert(!g.Update(11.4+i*.05,true));
    assert(g.Update(12.41,true));
    assert(!TxCheckpoint::Near(-1.,5.) && !TxCheckpoint::Near(10.1,10.));
    std::cout<<"Checkpoint plan: all 84/252 cases, workers, pair and input patterns OK\n";
}
