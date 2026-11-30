#pragma once
#include <cmath>
// Float32 VST3 buffers carry signals outside +/-1. A fixed audio level is
// not evidence of numerical divergence. The actual engine validates target
// stability and every internal state, reports failures explicitly, and the
// host independently rejects nonfinite inputs/outputs. Overload is reported
// separately, without changing valid PCM. This is NOT a loudness limiter.
namespace zpOutput {
inline bool finiteInput(const float* l,const float* r,unsigned n)noexcept{
    for(unsigned i=0;i<n;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))return false;return true;
}
struct Result{bool finite=true,overload=false;};
inline Result inspect(const float* l,const float* r,unsigned n)noexcept{
    Result result;for(unsigned i=0;i<n;++i){if(!std::isfinite(l[i])||!std::isfinite(r[i]))return {false,result.overload};
    result.overload|=std::abs(l[i])>1.f||std::abs(r[i])>1.f;}return result;
}
}
