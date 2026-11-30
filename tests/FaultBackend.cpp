// Public test-only backend; no original filter implementation or data.
#include "../host/EngineABI.h"
#include <cmath>
#include <limits>
namespace {
struct State{double rate;};
const char* name(unsigned i){return i<56?"Fault fixture":nullptr;}
int prepare(void* s,double rate,const ZPControls* p){if(!s||!p||p->filter==53||!std::isfinite(rate)||rate<=0)return 0;static_cast<State*>(s)->rate=rate;return 1;}
int process(void*,float* l,float* r,unsigned n,const ZPControls* p){
 if(!l||!r||!p)return 0;
 // 54 reports failure after partial writes; 55 lies about success with
 // a nonfinite right sample. A large finite output alone is NOT a fault.
 if(p->filter==54||p->filter==55){if(n){l[0]=1048576.f;r[0]=p->filter==55?std::numeric_limits<float>::quiet_NaN():-1048576.f;}return p->filter==55;}
 if(p->filter==52){for(unsigned i=0;i<n;++i){l[i]*=640.f;r[i]*=640.f;}return 1;}
 const float gain=p->filter?1.f-.5f*p->mix*p->morph:1.f;
 for(unsigned i=0;i<n;++i){l[i]*=gain;r[i]*=gain;}return 1;
}
double response(const ZPControls*,double,double){return 1.;}
const ZPApi api{zpVersion,sizeof(ZPApi),sizeof(State),alignof(State),name,prepare,process,response};
}
extern "C" __declspec(dllexport) const ZPApi* zp_get_api(){return &api;}
