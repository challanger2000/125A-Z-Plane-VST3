// Actual exported VST3 lifecycle oracle, usable with synthetic or private DLL.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
using namespace Steinberg;using namespace Steinberg::Vst;using namespace VST3::Hosting;
namespace {
void require(bool v,const char* s){if(!v)throw std::runtime_error(s);}
std::vector<char> save(IComponent& c){MemoryStream s;require(c.getState(&s)==kResultOk&&s.getSize()>9,"save");return {s.getData(),s.getData()+s.getSize()};}
std::string xml(const std::vector<char>& b){uint32 magic=0,n=0;require(b.size()>=9,"state size");std::memcpy(&magic,b.data(),4);std::memcpy(&n,b.data()+4,4);require(magic==0x21324356u&&n<=b.size()-9,"state framing");return {b.data()+8,n};}
std::vector<char> encode(const std::string& x){std::vector<char>b(x.size()+9);uint32 magic=0x21324356u,n=uint32(x.size());std::memcpy(b.data(),&magic,4);std::memcpy(b.data()+4,&n,4);std::memcpy(b.data()+8,x.data(),x.size());return b;}
std::string edit(std::string x,const std::string& id,const std::string& v){auto i=x.find("id=\""+id+"\"");require(i!=std::string::npos,"parameter id");auto b=x.rfind("<PARAM",i),e=x.find("/>",i);require(b!=std::string::npos&&e!=std::string::npos,"parameter tag");auto a=x.find("value=\"",b);require(a!=std::string::npos&&a<e,"value attribute");a+=7;auto z=x.find('"',a);require(z<e,"value end");x.replace(a,z-a,v);return x;}
void load(IComponent& c,std::vector<char> b){MemoryStream s(b.data(),b.size());require(c.setState(&s)==kResultOk,"restore");}
struct Block{
 std::array<float,256> l{},r{},ol{},orr{};Sample32* in[2]{l.data(),r.data()},*out[2]{ol.data(),orr.data()};AudioBusBuffers ib{},ob{};ProcessData d{};
 Block(){for(unsigned i=0;i<256;++i){l[i]=i==0?.1f:float(.01*std::sin(i*.13));r[i]=i==0?-.04f:float(.005*std::cos(i*.17));}ib.numChannels=ob.numChannels=2;ib.channelBuffers32=in;ob.channelBuffers32=out;d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.numSamples=256;d.numInputs=d.numOutputs=1;d.inputs=&ib;d.outputs=&ob;}
 void render(IAudioProcessor& p){require(p.process(d)==kResultOk,"process");for(unsigned i=0;i<256;++i)require(std::isfinite(ol[i])&&std::isfinite(orr[i]),"finite PCM");}
 double error(const Block& b)const{double e=0;for(unsigned i=0;i<256;++i)e=std::max({e,std::abs(double(ol[i])-b.ol[i]),std::abs(double(orr[i])-b.orr[i])});return e;}
};
}
int main(int argc,char** argv){try{
 require(argc==3,"StopRecallOracle <bundle> old|corrected");const bool old=std::string(argv[2])=="old";require(old||std::string(argv[2])=="corrected","mode");std::string err;auto module=Module::create(argv[1],err);require(bool(module),"module");HostApplication host;auto fac=module->getFactory();fac.setHostContext(&host);
 for(auto info:fac.classInfos())if(info.category()==kVstAudioEffectClass){unsigned total=0,mismatch=0,controls=0;
  for(bool stop:{false,true})for(double sr:{22050.,32000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.})for(auto pair:{std::pair{0u,3u},std::pair{3u,0u},std::pair{4u,7u},std::pair{8u,8u},std::pair{22u,39u}}){
   auto a=fac.createInstance<IComponent>(info.ID()),b=fac.createInstance<IComponent>(info.ID()),c=fac.createInstance<IComponent>(info.ID());require(bool(a)&&bool(b)&&bool(c),"instances");
   IComponent* comps[]={a.operator->(),b.operator->(),c.operator->()};IAudioProcessor* proc[3]{};
   for(int k=0;k<3;++k){auto& x=*comps[k];require(x.initialize(&host)==kResultOk,"initialize");require(x.queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc[k]))==kResultOk&&proc[k],"processor");require(x.activateBus(kAudio,kInput,0,true)==kResultOk&&x.activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");ProcessSetup s{};s.processMode=kRealtime;s.symbolicSampleSize=kSample32;s.sampleRate=sr;s.maxSamplesPerBlock=256;require(proc[k]->setupProcessing(s)==kResultOk,"setup");}
   const auto base=xml(save(*a));auto A=encode(edit(base,"filter",std::to_string(pair.first)));auto bx=edit(base,"filter",std::to_string(pair.second));if(pair.first==pair.second)bx=edit(bx,"morph","0.9");auto B=encode(bx);
   load(*a,A);load(*b,B);load(*c,A);
   for(int k=0;k<3;++k)require(comps[k]->setActive(true)==kResultOk,"activate");
   if(stop){
    for(int k:{0,2})require(proc[k]->setProcessing(true)==kResultOk,"initial start");
    Block warmA,warmC;warmA.render(*proc[0]);warmC.render(*proc[2]);
    for(int k:{0,2})require(proc[k]->setProcessing(false)==kResultOk,"stop");
   }
   load(*a,B);load(*c,B);
   require(c->setActive(false)==kResultOk&&c->setActive(true)==kResultOk,"reactivate control");
   for(int k=0;k<3;++k)require(proc[k]->setProcessing(true)==kResultOk,"start");
   Block x,y,z;x.render(*proc[0]);y.render(*proc[1]);z.render(*proc[2]);const auto e=x.error(y),ctrl=z.error(y);
   require(xml(save(*a))==xml(save(*b))&&xml(save(*c))==xml(save(*b)),"same saved state");
   require(ctrl==0,"fresh/deactivate-reactivate control mismatch");++controls;++total;mismatch+=e!=0;
   // Repeated start of running component must preserve its state.
   require(proc[2]->setProcessing(true)==kResultOk,"repeated start");
   Block continuationB,continuationC;continuationB.render(*proc[1]);continuationC.render(*proc[2]);require(continuationB.error(continuationC)==0,"repeated start reset running state");
   std::cout<<"stop="<<stop<<" rate="<<sr<<" A="<<pair.first<<" B="<<pair.second<<" max_error="<<e<<" control="<<ctrl<<"\n";
   for(int k=0;k<3;++k){require(proc[k]->setProcessing(false)==kResultOk&&comps[k]->setActive(false)==kResultOk,"cleanup");proc[k]->release();require(comps[k]->terminate()==kResultOk,"terminate");}
  }
  require(total==90&&controls==90&&(old?mismatch==90:mismatch==0),"stop/recall/start regression");std::cout<<"PASS detecting oracle mode="<<argv[2]<<" cases="<<total<<" mismatches="<<mismatch<<" controls="<<controls<<"\n";return 0;
 }
 throw std::runtime_error("audio class missing");
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
