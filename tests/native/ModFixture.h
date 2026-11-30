#pragma once
#include "../../host/EngineABI.h"
#include <array>
constexpr std::array<double,4> Rates{44100.,48000.,96000.,192000.};
constexpr unsigned Modes=4,Stride=257;
inline ZPControls modFixture(unsigned f,unsigned mode){
 ZPControls p{};p.filter=f;p.morph=.37f;p.resonance=.42f;p.mix=.81f;p.lfoRate=17.137f;p.stepRate=37.123f;
 p.lfoDepth=(mode==0||mode==3)?.27f:0.f;p.envDepth=(mode==1||mode==3)?.35f:0.f;p.stepDepth=(mode==2||mode==3)?.31f:0.f;
 const float step[]={0,.9f,.2f,.7f,1,.4f,.8f,.1f};for(int i=0;i<8;i++)p.steps[i]=step[i];
 const int dd[]={32,96,64,32,96,64};for(int i=0;i<6;i++)p.dynamic[i]=dd[i];
 const int d[]={3,32,64,96,64};for(int i=0;i<5;i++)p.designer[0][i]=d[i];return p;
}
inline void modInput(unsigned t,double sr,float& l,float& r){
 float scale=t<unsigned(sr*.09)?1.f:t<unsigned(sr*.17)?.03f:.7f;
 l=scale*float(int((t*17+3)%53)-26)*.002f;r=scale*float(int((t*11+7)%31)-15)*.003f;
}
inline bool checkpoint(unsigned n,unsigned count){return n%Stride==0||n+1==count;}
