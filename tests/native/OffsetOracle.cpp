// Independent PCM oracle, only for the public synthetic gain fixture.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <string>
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace VST3::Hosting;
namespace {
constexpr ParamID filter=872991608u,morph=104083720u,mix=108124u;
void check(bool v,const char* why){if(!v)throw std::runtime_error(why);}
struct Point {int frame;ParamID id;double value;};
// Step discontinuities have the preceding old-value point as required by VST3.
// Ramp case uses slopes with exact binary fractions (independent expected PCM).
constexpr Point steps[]={{0,morph,0.},{30,morph,0.},{31,morph,1.},
 {62,morph,1.},{63,morph,.5},{94,morph,.5},{95,morph,0.},{126,morph,0.},{127,morph,1.},
 {0,mix,1.},{63,mix,1.},{64,mix,.5}};
constexpr Point ramps[]={{0,morph,0.},{32,morph,1.},{64,morph,.5},{96,morph,0.},{127,morph,0.},
 {0,mix,1.},{32,mix,.5},{64,mix,1.},{96,mix,.5},{127,mix,.5}};
double valueAt(const Point* points,size_t count,ParamID id,int frame){
 double prev= id==mix?1.:.5;int start=-1;
 for(size_t i=0;i<count;++i){const auto& p=points[i];if(p.id!=id)continue;
  if(frame<=p.frame){return prev+(p.value-prev)*double(frame-start)/double(p.frame-start);}
  prev=p.value;start=p.frame;
 }return prev;
}
std::vector<float> run(const std::string& path,int block,bool ramp){
 std::string error;auto module=Module::create(path,error);check(bool(module),"module open");
 HostApplication host;auto factory=module->getFactory();factory.setHostContext(&host);
 for(const auto& info:factory.classInfos()){
  if(info.category()!=kVstAudioEffectClass)continue;
  auto c=factory.createInstance<IComponent>(info.ID());check(bool(c),"component create");
  check(c->initialize(&host)==kResultOk,"initialize");
  IAudioProcessor* proc=nullptr;check(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
  bool active=false,processing=false;
  try{
   check(c->activateBus(kAudio,kInput,0,true)==kResultOk,"input activate");
   check(c->activateBus(kAudio,kOutput,0,true)==kResultOk,"output activate");
   ProcessSetup setup{};setup.processMode=kRealtime;setup.sampleRate=48000.;setup.symbolicSampleSize=kSample32;setup.maxSamplesPerBlock=128;
   check(proc->setupProcessing(setup)==kResultOk,"setup");
   check(c->setActive(true)==kResultOk,"active");active=true;
   check(proc->setProcessing(true)==kResultOk,"processing");processing=true;
   std::vector<float> out;
   ProcessContext ctx{};ctx.sampleRate=48000.;ctx.state=ProcessContext::kPlaying;
   for(int pos=0;pos<128;pos+=block){
    int n=std::min(block,128-pos);
    std::array<float,128> inL,inR,outL{},outR{};inL.fill(.5f);inR.fill(-.25f);
    Sample32* in[]{inL.data(),inR.data()},*outp[]{outL.data(),outR.data()};
    AudioBusBuffers input{},output{};input.numChannels=output.numChannels=2;input.channelBuffers32=in;output.channelBuffers32=outp;
    ParameterChanges changes(8);
    const auto* points=ramp?ramps:steps;const auto count=ramp?std::size(ramps):std::size(steps);
    auto add=[&](ParamID id,int frame,double value){
      int32 index=0,point=0;auto* queue=changes.addParameterData(id,index);check(queue!=nullptr,"queue");
      check(queue->addPoint(frame-pos,value,point)==kResultOk,"add point");
    };
    if(pos==0)add(filter,0,1./55.);
    for(ParamID id:{morph,mix}){
      int last=-1;
      for(size_t k=0;k<count;++k){const auto& p=points[k];if(p.id==id&&p.frame>=pos&&p.frame<pos+n){add(id,p.frame,p.value);last=p.frame;}}
      // Host sends the end of the current segment, even when no global breakpoint occurs.
      // No synthetic point at block start: exercise VST3 implicit previous point at -1.
      if(last!=pos+n-1)add(id,pos+n-1,valueAt(points,count,id,pos+n-1));
    }
    ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.numSamples=n;
    d.numInputs=d.numOutputs=1;d.inputs=&input;d.outputs=&output;d.inputParameterChanges=&changes;
    ctx.projectTimeSamples=pos;d.processContext=&ctx;
    check(proc->process(d)==kResultOk,"process");
    for(int i=0;i<n;++i){out.push_back(outL[i]);out.push_back(outR[i]);}
   }
   check(proc->setProcessing(false)==kResultOk,"stop");processing=false;
   check(c->setActive(false)==kResultOk,"deactivate");active=false;
   proc->release();proc=nullptr;check(c->terminate()==kResultOk,"terminate");return out;
  }catch(...){if(proc){if(processing)proc->setProcessing(false);if(active)c->setActive(false);proc->release();c->terminate();}throw;}
 }
 throw std::runtime_error("audio class absent");
}
int mismatches(const std::vector<float>& audio,bool ramp){
 check(audio.size()==256,"audio length");
 const auto* points=ramp?ramps:steps;const auto count=ramp?std::size(ramps):std::size(steps);
 int mismatches=0;
 for(int n=0;n<128;++n){
  const float m=float(valueAt(points,count,morph,n)),w=float(valueAt(points,count,mix,n));
  const float gain=1.f-.5f*w*m;
  if(audio[2*n]!=.5f*gain||audio[2*n+1]!=-.25f*gain)++mismatches;
 }return mismatches;
}
}
int main(int argc,char** argv){
 try{
  check(argc==3,"usage: OffsetOracle old.vst3 new.vst3");
  const auto old=run(argv[1],128,true);const int oldWrong=mismatches(old,true);
  std::cout<<"P006 wrapper incorrect linear-ramp frames: "<<oldWrong<<"\n";
  check(oldWrong>0,"negative control did not detect P006 missing interpolation");
  for(bool ramp:{false,true}){
    auto baseline=run(argv[2],128,ramp);check(mismatches(baseline,ramp)==0,"new 128-frame exact PCM mismatch");
    for(int b:{1,7,17,31,32,63,64,127}){auto test=run(argv[2],b,ramp);check(mismatches(test,ramp)==0,"curve PCM mismatch");check(test==baseline,"partition PCM mismatch");std::cout<<"PASS "<<(ramp?"ramp":"step")<<" block "<<b<<"\n";}
  }
  std::cout<<"PASS exact synthetic stereo VST3 step and linear automation; negative control detected\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
}
