#pragma once
#include <array>
#include "../../host/EngineABI.h"
// Public deterministic test stimulus and documented public host defaults.
// No original filter coefficient tables, private audio or extracted code.
constexpr unsigned Frames=1024, Profiles=3;
constexpr std::array<double,4> Rates{44100.,48000.,96000.,192000.};
inline ZPControls fixture(unsigned f,unsigned profile){
 ZPControls p{};p.filter=f;p.morph=float(profile)*.5f;p.resonance=1.f-p.morph;p.mix=profile==0?.5f:1.f;
 p.lfoRate=.5f;p.stepRate=2.f;const int dd[]={32,96,64,32,96,64};for(int i=0;i<6;++i)p.dynamic[i]=dd[i];
 const int d[]={3,32,64,96,64};for(int i=0;i<5;++i)p.designer[0][i]=d[i];return p;
}
inline void input(unsigned n,float& l,float& r){
 l=n==0?.015625f:float(int((n*17+3)%53)-26)*(1.f/65536.f);
 r=n==5?-.0078125f:float(int((n*11+7)%31)-15)*(1.f/65536.f);
}