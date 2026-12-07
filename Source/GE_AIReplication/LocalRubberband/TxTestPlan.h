#pragma once
namespace TxTest {
constexpr int Patterns=6, Conditions=3, Repeats=3, Count=Patterns*Conditions*Repeats;
struct Case { int id,pattern,condition,repeat; double loss; };
inline Case Get(int id) { int c=id%Conditions; return {id,(id/Conditions)%Patterns,c,id/(Patterns*Conditions),c==1?.25:c==2?1.2:0.}; }
// Keep the three network conditions of each pattern/repeat on the same worker.
inline int NextForWorker(int start,int worker,int workers) {
    for(int i=start;i<Count;++i) if((i/Conditions)%workers==worker) return i;
    return Count;
}
// Paired OFF/ON cases share pattern, network condition, repeat and worker.
constexpr int AmrCount=Count*2;
inline Case GetAmr(int id) { auto c=Get(id/2); c.id=id; return c; }
inline bool AmrEnabled(int id) { return (id%2)!=0; }
inline int NextAmrForWorker(int start,int worker,int workers) {
    for(int i=start;i<AmrCount;++i) if((i/(2*Conditions))%workers==worker) return i;
    return AmrCount;
}
struct Input { double x,y; };
// Loss onset at 1s, movement changes at 1.10s; same time in normal sham.
inline Input Intent(int p,double t) {
    if(t>=3.0) return {0,0};
    if(p==1) return t<1.10?Input{0,0}:Input{1,0};
    if(t<1.10) return {1,0};
    if(p==2) return {0,0};
    if(p==3) return {0,1};
    if(p==4) return {-1,0};
    return {1,0};
}
}
