// TEST ONLY. No original data or filter algorithm. Never ship this DLL.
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
    // Distinct test-only sensitivity to input and output trim detects swapped ABI fields.
    if(p->inputGain!=1.f||p->outputGain!=1.f){
#if defined(ZP_TEST_SWAP_GAINS)
        const float ig=p->outputGain,og=p->inputGain;
#else
        const float ig=p->inputGain,og=p->outputGain;
#endif
        const float wet=(p->filter?1.f-.5f*p->morph:1.f)*ig*ig*og;gain=(1.f-p->mix)+p->mix*wet;
    }
    for(unsigned i=0;i<n;++i){l[i]=std::isfinite(l[i])?l[i]*gain:0;r[i]=std::isfinite(r[i])?r[i]*gain:0;}return 1;
}
double response(const ZPControls* p,double,double){return p&&p->filter?1.-.5*p->mix*p->morph:1.;}
const ZPApi api{zpVersion,sizeof(ZPApi),sizeof(State),alignof(State),name,prep,process,response};
}
extern "C" __declspec(dllexport) const ZPApi* zp_get_api(){return &api;}
