#include "../../../Source/GE_AIReplication/Private/Research/OwnerRecovery/MovementRecovery/TxAmrObservation.h"
#include "../../../Source/GE_AIReplication/Private/Research/OwnerRecovery/Experiments/TxTestPlan.h"
#include <cassert>
#include <iostream>
int main() {
    double since=-1,last=-1;
    using TxAmrObservation::Update;
    for(int i=0;i<5;++i) assert(!Update(i*.05,9,true,since,last));
    assert(Update(.26,10,true,since,last));
    assert(!Update(.28,11,true,since,last));
    assert(!Update(.3,0,true,since,last));
    assert(!Update(.6,0,true,since,last)); // sample gap
    assert(!Update(.61,0,false,since,last)); // loss
    assert(!Update(.7,0,true,since,last));
    assert(!Update(.6,0,true,since,last)); // clock regression
    for(int workers=1;workers<=18;++workers) {
        int counts[108]={};
        for(int w=0;w<workers;++w) for(int i=TxTest::NextAmrForWorker(0,w,workers);i<108;i=TxTest::NextAmrForWorker(i+1,w,workers)) {
            ++counts[i]; auto c=TxTest::GetAmr(i),b=TxTest::Get(i/2);
            assert(c.id==i && c.pattern==b.pattern && c.condition==b.condition && c.repeat==b.repeat && c.loss==b.loss);
            assert(TxTest::AmrEnabled(i)==bool(i%2)); assert((i/6)%workers==w);
        }
        for(int count:counts) assert(count==1);
    }
    std::cout<<"AMR observation and paired plan tests passed\n";
}
