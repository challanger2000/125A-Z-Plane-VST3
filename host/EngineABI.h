#pragma once
// Public transport interface. No original data or DSP implementation here.
struct ZPControls {
    unsigned filter;
    float morph, resonance, mix, lfoRate, lfoDepth, envDepth, stepRate, stepDepth;
    float steps[8];
    int dynamic[6];
    int designer[6][5]; // type, A frequency, A resonance, B frequency, B resonance
};
struct ZPApi {
    unsigned version, size, stateBytes, alignment;
    const char* (*name)(unsigned);
    int (*prepare)(void*,double,const ZPControls*);
    int (*process)(void*,float*,float*,unsigned,const ZPControls*);
    double (*response)(const ZPControls*,double,double);
};
using ZPGetApi = const ZPApi* (*)();
static_assert(sizeof(unsigned)==4 && sizeof(int)==4 && sizeof(float)==4);
inline constexpr unsigned zpVersion=1, zpStateCapacity=8192, zpAlignment=64;
