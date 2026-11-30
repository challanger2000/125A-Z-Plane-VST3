// Actual exported Windows VST3 ABI, test-only fault DLL. Old P013 is the negative control.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <array>
#include <limits>
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace Steinberg;using namespace Steinberg::Vst;using namespace VST3::Hosting;
void check(bool v,const char* s){if(!v)throw std::runtime_error(s);}
ParamID idFor(const char* s){uint32 h=0;while(*s)h=h*31+unsigned(*s++);return h&0x7fffffffu;}
void add(ParameterChanges& c,ParamID id,int offset,double v){int32 i=0,p=0;auto* q=c.addParameterData(id,i);check(q&&q->addPoint(offset,v,p)==kResultOk,"queue");}
void flush(IAudioProcessor& p,unsigned f,bool bypass){ParameterChanges q(2);add(q,idFor("filter"),0,f/55.);add(q,idFor("bypass"),0,bypass?1.:0.);ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.inputParameterChanges=&q;check(p.process(d)==kResultOk,"flush");}
struct Block{
 std::array<float,128> l{},r{},ol{},orr{};
 Sample32* in[2]{l.data(),r.data()},*out[2]{ol.data(),orr.data()};
 AudioBusBuffers ib{},ob{};ProcessData d{};
 Block(){l.fill(.25f);r.fill(-.125f);ol.fill(123);orr.fill(123);ib.numChannels=ob.numChannels=2;ib.channelBuffers32=in;ob.channelBuffers32=out;d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.numSamples=128;d.numInputs=d.numOutputs=1;d.inputs=&ib;d.outputs=&ob;}
 bool silent()const{return std::all_of(ol.begin(),ol.end(),[](float v){return v==0;})&&std::all_of(orr.begin(),orr.end(),[](float v){return v==0;});}
 bool extreme()const{return std::any_of(ol.begin(),ol.end(),[](float v){return v==1048576.f;});}
 bool normal(bool bypass)const{float g=bypass?1.f:.75f;for(unsigned i=0;i<128;i++)if(ol[i]!=.25f*g||orr[i]!=-.125f*g)return false;return true;}
};
void test(const std::string& path,bool old,unsigned fault,bool bypass){
 std::string err;auto m=Module::create(path,err);check(bool(m),"load");HostApplication host;auto fac=m->getFactory();fac.setHostContext(&host);
 for(auto info:fac.classInfos()){if(info.category()!=kVstAudioEffectClass)continue;
 auto c=fac.createInstance<IComponent>(info.ID());check(bool(c)&&c->initialize(&host)==kResultOk,"init");IAudioProcessor* p=nullptr;check(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&p))==kResultOk&&p,"processor");
 check(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
 ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=48000;setup.maxSamplesPerBlock=128;
 check(p->setupProcessing(setup)==kResultOk,"setup");
 if(fault==53){flush(*p,53,bypass);auto result=c->setActive(true);check(old?result==kResultOk:result!=kResultOk,"prepare failure status");if(old)c->setActive(false);}
 else{
  flush(*p,1,bypass);check(c->setActive(true)==kResultOk&&p->setProcessing(true)==kResultOk,"start");
  Block normal;check(p->process(normal.d)==kResultOk&&normal.normal(bypass),"positive PCM");
  ParameterChanges q(1);add(q,idFor("filter"),31,1./55.);add(q,idFor("filter"),32,fault/55.);
  Block bad;bad.d.inputParameterChanges=&q;auto result=p->process(bad.d);
  check(old?(result==kResultOk&&bad.extreme()):(result!=kResultOk&&bad.silent()),"fault return / complete host PCM");
  flush(*p,1,bypass);Block recovered;check(p->process(recovered.d)==kResultOk&&recovered.normal(bypass),"recovery PCM");
  check(p->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"stop");
 }
 p->release();check(c->terminate()==kResultOk,"terminate");std::cout<<"PASS "<<(old?"P013 negative":"P016 positive")<<" fault="<<fault<<" bypass="<<bypass<<"\n";return;
 }throw std::runtime_error("audio class");
}
void extended(const std::string& path,bool previous){
 std::string err;auto m=Module::create(path,err);check(bool(m),"load");HostApplication host;auto fac=m->getFactory();fac.setHostContext(&host);
 for(auto info:fac.classInfos())if(info.category()==kVstAudioEffectClass){
  auto c=fac.createInstance<IComponent>(info.ID());check(bool(c)&&c->initialize(&host)==kResultOk,"init");IAudioProcessor* p=nullptr;check(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&p))==kResultOk&&p,"processor");
  check(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
  ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=48000;setup.maxSamplesPerBlock=128;
  check(p->setupProcessing(setup)==kResultOk,"setup");flush(*p,1,false);
  check(c->setActive(true)==kResultOk&&p->setProcessing(true)==kResultOk,"start");
  Block normal;check(p->process(normal.d)==kResultOk&&normal.normal(false),"normal");
  flush(*p,52,false);Block high;auto result=p->process(high.d);
  bool valid=true;for(unsigned i=0;i<128;++i)valid&=high.ol[i]==160.f&&high.orr[i]==-80.f;
  check(previous?(result!=kResultOk&&high.silent()):(result==kResultOk&&valid),"finite high-gain classification");
  flush(*p,1,false);Block restored;check(p->process(restored.d)==kResultOk&&restored.normal(false),"recover after finite signal");
  flush(*p,54,false);Block bad;check(p->process(bad.d)!=kResultOk&&bad.silent(),"render failure");
  for(int i=0;i<2;++i){flush(*p,53,false);Block b;check(p->process(b.d)!=kResultOk&&b.silent(),"failed recovery prepare");}
  flush(*p,1,false);Block good;result=p->process(good.d);
  check(previous?(result!=kResultOk&&good.silent()):(result==kResultOk&&good.normal(false)),"retry after repeated recovery failure");
  check(c->setActive(false)==kResultOk,"deactivate");
  flush(*p,1,false);check(c->setActive(true)==kResultOk&&p->setProcessing(true)==kResultOk,"fresh start");
  flush(*p,53,false);auto stop=p->setProcessing(false);auto start=p->setProcessing(true);
  check(previous?(stop==kResultOk&&start==kResultOk):(stop!=kResultOk&&start!=kResultOk),"truthful stop/start status");
  flush(*p,1,false);check(p->setProcessing(true)==kResultOk,"valid restart");Block restarted;result=p->process(restarted.d);
  check(previous?(result!=kResultOk&&restarted.silent()):(result==kResultOk&&restarted.normal(false)),"restart PCM");
  if(!previous){
   Block invalid;invalid.l[0]=std::numeric_limits<float>::quiet_NaN();check(p->process(invalid.d)!=kResultOk&&invalid.silent(),"nonfinite input");
   Block clean;check(p->process(clean.d)==kResultOk&&clean.normal(false),"nonfinite input recovery");
   check(p->setProcessing(false)==kResultOk,"valid stop");
  }
  check(c->setActive(false)==kResultOk,"stop active");p->release();check(c->terminate()==kResultOk,"terminate");
  std::cout<<"PASS "<<(previous?"P018 negative finite gain muted, repeated recovery/restart stuck":"P020 finite +160/-80 FS passed exactly, repeated recovery/restart/invalid input recovered")<<"\n";return;
 }throw std::runtime_error("class");
}
int main(int argc,char** argv){try{check(argc==4,"old P013, old P018, new");for(bool bypass:{false,true})for(unsigned f:{53u,54u,55u}){test(argv[1],true,f,bypass);test(argv[3],false,f,bypass);}extended(argv[2],true);extended(argv[3],false);std::cout<<"PASS fault status, full-block silence and exact recovery PCM; finite gain separated from numerical failure\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
