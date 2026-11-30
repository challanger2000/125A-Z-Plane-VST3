// TEST ONLY: deterministic prepare-dependent output and history, no original DSP.
#include "../host/EngineABI.h"
#include <cmath>
namespace {
struct State { float gain; float historyL,historyR; };
const char* name(unsigned i){return i<=55?"Lifecycle fixture":nullptr;}
int prepare(void* s,double rate,const ZPControls* p){
    if(!s||!p||!zpSupportedRate(rate))return 0;
    *static_cast<State*>(s)={.125f+float(p->filter)/128.f+p->morph/4.f,0,0};return 1;
}
int process(void* s,float* l,float* r,unsigned n,const ZPControls* p){
    if(!s||!l||!r||!p)return 0;
    auto& q=*static_cast<State*>(s);
    for(unsigned i=0;i<n;++i){q.historyL=.25f*q.historyL+l[i]*q.gain;q.historyR=.25f*q.historyR+r[i]*q.gain;l[i]=q.historyL;r[i]=q.historyR;}return 1;
}
double response(const ZPControls*,double,double){return 1.;}
const ZPApi api{zpVersion,sizeof(ZPApi),sizeof(State),alignof(State),name,prepare,process,response};
}
extern "C" __declspec(dllexport) const ZPApi* zp_get_api(){return &api;}
