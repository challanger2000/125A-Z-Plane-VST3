#pragma once
// Public transport interface. No original data or DSP implementation here.
struct ZPControls {
    unsigned filter;
    float morph, resonance, mix, lfoRate, lfoDepth, envDepth, stepRate, stepDepth;
    float steps[8];
    int dynamic[6];
    int designer[6][5]; // type, A frequency, A resonance, B frequency, B resonance
    float inputGain=1.f, outputGain=1.f; // linear wet-path trim; unity for legacy controls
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
inline constexpr unsigned zpVersion=2, zpStateCapacity=8192, zpAlignment=64;

// Negotiation contract; unsupported rates must be rejected during setup, not after activation.
inline constexpr bool zpSupportedRate(double r) noexcept {
    return r==22050.||r==32000.||r==44100.||r==48000.||r==88200.||r==96000.||r==176400.||r==192000.||r==384000.;
}
