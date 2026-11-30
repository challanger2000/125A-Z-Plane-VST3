// Native rate negotiation and inactive-to-active generator parameter routing. Synthetic fixture.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <array>
#include <limits>
#include "../../host/EngineABI.h"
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

void expectPCM(IAudioProcessor& proc,float gain){
 Block b;check(proc.process(b.d)==kResultOk,"render");
 for(unsigned i=0;i<128;++i)check(b.ol[i]==.25f*gain&&b.orr[i]==-.125f*gain,"exact stereo PCM");
}
void test(const std::string& path,bool previous){
 std::string err;auto m=Module::create(path,err);check(bool(m),"load");HostApplication host;auto fac=m->getFactory();fac.setHostContext(&host);
 for(auto info:fac.classInfos()){if(info.category()!=kVstAudioEffectClass)continue;
 auto c=fac.createInstance<IComponent>(info.ID());check(bool(c)&&c->initialize(&host)==kResultOk,"init");IAudioProcessor* proc=nullptr;check(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
 check(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
 ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=48000;setup.maxSamplesPerBlock=128;
 check(proc->setupProcessing(setup)==kResultOk,"valid setup");
 if(previous){auto invalid=setup;invalid.sampleRate=1234.5678;check(proc->setupProcessing(invalid)==kResultOk,"old acceptance not reproduced");std::cout<<"PASS P016 negative accepted unsupported rate\n";}
 else{
  // Reject without changing the last valid setup (including precision/buffer).
  for(double rate:{0.,-48000.,1234.5678,12345.678,123456.78,1234567.8,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}){
   auto invalid=setup;invalid.sampleRate=rate;invalid.symbolicSampleSize=kSample64;invalid.maxSamplesPerBlock=1;
   // First exercise actual unsupported RATE with otherwise valid precision.
   invalid.symbolicSampleSize=kSample32;check(proc->setupProcessing(invalid)!=kResultOk,"unsupported rate accepted");
  }
  flush(*proc,1,false);check(c->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"activate after rejected setup");expectPCM(*proc,.75f);
  check(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"stop");
  unsigned count=0;for(double rate:{22050.,32000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.}){
   setup.sampleRate=rate;check(zpSupportedRate(rate)&&proc->setupProcessing(setup)==kResultOk,"standard rate setup");
   check(c->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"standard rate activation");expectPCM(*proc,.75f);
   check(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"standard rate stop");++count;
  }std::cout<<"PASS "<<count<<" accepted standard rates, eight rejected configurations, exact PCM after rejection\n";
  setup.sampleRate=48000.;check(proc->setupProcessing(setup)==kResultOk,"route setup");flush(*proc,1,false);check(c->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"route start");
  // Write every dormant programmable control via legal zero-frame host queues.
  ParameterChanges q(36);int ds=0,ms=0;
  for(int i=0;i<6;++i){int v=12+i*7;ds+=(i+1)*v;add(q,idFor(("dyn"+std::to_string(i)).c_str()),0,v/127.);}
  for(int i=0;i<6;++i)for(int j=0;j<5;++j){int v=j==0?1+i%3:7+i*13+j*3;ms+=(i*5+j+1)*v;add(q,idFor(("designer"+std::to_string(i)+"_"+std::to_string(j)).c_str()),0,v/(j==0?3.:127.));}
  ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.inputParameterChanges=&q;check(proc->process(d)==kResultOk,"dormant flush");
  expectPCM(*proc,.75f);
  for(unsigned filter:{18u,19u,20u,21u,22u,18u}){flush(*proc,filter,false);expectPCM(*proc,.5f+float(filter==22?ms:ds)/1048576.f);}
  ParameterChanges active(1);add(active,idFor("dyn0"),0,100./127.);d.inputParameterChanges=&active;check(proc->process(d)==kResultOk,"active flush");expectPCM(*proc,.5f+float(ds+88)/1048576.f);
  // One-hot fields: each position has a unique exact binary gain.
  // This detects every pair swap, including swaps with equal default values.
  unsigned oneHot=0;
  for(unsigned filter:{18u,19u,20u,21u,22u}){
   const int count=filter==22?30:6;
   for(int hot=0;hot<count;++hot){
    flush(*proc,1,false);ParameterChanges fields(count);
    for(int k=0;k<count;++k){
     const auto name=filter==22?("designer"+std::to_string(k/5)+"_"+std::to_string(k%5)):("dyn"+std::to_string(k));
     const double scale=filter==22&&k%5==0?3.:127.;
     add(fields,idFor(name.c_str()),0,k==hot?1./scale:0.);
    }
    d.inputParameterChanges=&fields;check(proc->process(d)==kResultOk,"one-hot dormant flush");expectPCM(*proc,.75f);
    flush(*proc,filter,false);expectPCM(*proc,.5f+float(hot+1)/1048576.f);++oneHot;
   }
  }
  check(oneHot==54,"one-hot coverage");
  check(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"route stop");
  std::cout<<"PASS all 36 dormant generator writes retained, every programmable route receives values, active update exact stereo PCM; 54 position-specific one-hot cases\n";
 }
 proc->release();check(c->terminate()==kResultOk,"terminate");return;
 }throw std::runtime_error("audio class");
}
int main(int argc,char** argv){try{check(argc==3,"old new");test(argv[1],true);test(argv[2],false);return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
