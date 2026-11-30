// TEST ONLY. Generator-routing-sensitive synthetic backend. Never ship.
#include "../host/EngineABI.h"
#include <cmath>
#include <cstdio>
namespace {
struct State{double rate;};
const char* name(unsigned i){
    static char labels[56][24]{};
    static bool init=[](){for(unsigned j=0;j<56;++j)std::snprintf(labels[j],sizeof labels[j],"Synthetic %u",j);return true;}();
    (void)init;return i<56?labels[i]:nullptr;
}
int prep(void* s,double rate,const ZPControls*){if(!s||!std::isfinite(rate)||rate<=0)return 0;static_cast<State*>(s)->rate=rate;return 1;}
int process(void* s,float* l,float* r,unsigned n,const ZPControls* p){
    if(!s||!l||!r||!p)return 0;
    float gain=p->filter?1.f-.5f*p->mix*p->morph:1.f;
    if(p->filter>=18&&p->filter<=21){int sum=0;for(int i=0;i<6;++i)sum+=(i+1)*p->dynamic[i];gain=.5f+float(sum)/1048576.f;}
    if(p->filter==22){int sum=0;for(int i=0;i<6;++i)for(int j=0;j<5;++j)sum+=(i*5+j+1)*p->designer[i][j];gain=.5f+float(sum)/1048576.f;}
    for(unsigned i=0;i<n;++i){l[i]=std::isfinite(l[i])?l[i]*gain:0;r[i]=std::isfinite(r[i])?r[i]*gain:0;}return 1;
}
double response(const ZPControls* p,double,double){return p&&p->filter?1.-.5*p->mix*p->morph:1.;}
const ZPApi api{zpVersion,sizeof(ZPApi),sizeof(State),alignof(State),name,prep,process,response};
}
extern "C" __declspec(dllexport) const ZPApi* zp_get_api(){return &api;}
