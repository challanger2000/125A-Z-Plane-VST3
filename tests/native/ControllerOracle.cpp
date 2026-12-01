// Real exported component and connected edit controller, synthetic DSP only.
// A controller-display update must not overwrite an already accepted audio queue.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace Steinberg;using namespace Steinberg::Vst;using namespace VST3::Hosting;
constexpr ParamID filter=872991608u,morph=104083720u,mix=108124u;
void ck(bool b,const char* why){if(!b)throw std::runtime_error(why);}
void add(ParameterChanges& q,ParamID id,double value){int32 ix=0,pt=0;auto* v=q.addParameterData(id,ix);ck(v&&v->addPoint(0,value,pt)==kResultOk,"queue");}
double saved(IComponent& c){MemoryStream s;ck(c.getState(&s)==kResultOk&&s.getSize()>9,"state");uint32 m,n;std::memcpy(&m,s.getData(),4);std::memcpy(&n,s.getData()+4,4);ck(m==0x21324356u&&n<static_cast<uint64_t>(s.getSize())-8,"state header");std::string xml(s.getData()+8,n);auto p=xml.find("id=\"morph\"");ck(p!=std::string::npos,"morph");auto a=xml.rfind("<PARAM",p),v=xml.find("value=\"",a);ck(v!=std::string::npos,"value");return std::stod(xml.substr(v+7));}
void run(const std::string& path,bool old,int mode){
 std::string error;auto m=Module::create(path,error);ck(bool(m),"load");HostApplication host;auto fac=m->getFactory();fac.setHostContext(&host);
 for(auto info:fac.classInfos()){if(info.category()!=kVstAudioEffectClass)continue;
 auto c=fac.createInstance<IComponent>(info.ID());ck(bool(c)&&c->initialize(&host)==kResultOk,"component init");
 IAudioProcessor* proc=nullptr;ck(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
 for(auto ci:fac.classInfos()){if(ci.category()!=kVstComponentControllerClass)continue;
 auto ctrl=fac.createInstance<IEditController>(ci.ID());ck(bool(ctrl)&&ctrl->initialize(&host)==kResultOk,"controller init");
 IConnectionPoint *a=nullptr,*b=nullptr;ck(c->queryInterface(IConnectionPoint::iid,reinterpret_cast<void**>(&a))==kResultOk&&a&&ctrl->queryInterface(IConnectionPoint::iid,reinterpret_cast<void**>(&b))==kResultOk&&b,"connection points");
 ck(a->connect(b)==kResultOk&&b->connect(a)==kResultOk,"connect");ck(ctrl->getParameterCount()==(old?54:56),"controller count");
 ck(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
 ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=48000;setup.maxSamplesPerBlock=64;
 ck(proc->setupProcessing(setup)==kResultOk&&c->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"start");
 ProcessContext ctx{};ctx.sampleRate=48000;ctx.state=mode==1?ProcessContext::kPlaying:0;
 auto flush=[&](double v){ParameterChanges q(3);add(q,filter,1./55.);add(q,mix,1.);add(q,morph,v);ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.inputParameterChanges=&q;d.processContext=mode==2?nullptr:&ctx;ck(proc->process(d)==kResultOk,"flush");};
 flush(.25);ck(ctrl->setParamNormalized(morph,.25)==kResultOk,"controller initial");flush(.75);ck(saved(*c)==.75,"queue accepted");
 // Delayed controller feedback while stopped or missing context. P013 writes it
 // into the component; P016 treats it as display-only, in all three modes.
 ck(ctrl->setParamNormalized(morph,.125)==kResultOk,"delayed display value");
 const double expected=old&&mode!=1?.125:.75;ck(saved(*c)==expected,"controller overwrote / failed to preserve processor state");
 std::array<float,64> l,r,ol{},orr{};l.fill(.5);r.fill(-.25);Sample32* in[]{l.data(),r.data()},*out[]{ol.data(),orr.data()};AudioBusBuffers ib{},ob{};ib.numChannels=ob.numChannels=2;ib.channelBuffers32=in;ob.channelBuffers32=out;ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.numSamples=64;d.numInputs=d.numOutputs=1;d.inputs=&ib;d.outputs=&ob;d.processContext=mode==2?nullptr:&ctx;ck(proc->process(d)==kResultOk,"audio");
 const float g=1.f-.5f*float(expected);for(int i=0;i<64;i++)ck(ol[i]==.5f*g&&orr[i]==-.25f*g,"actual PCM");
 ck(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"stop");
 ck(b->disconnect(a)==kResultOk&&a->disconnect(b)==kResultOk,"disconnect");a->release();b->release();proc->release();ck(ctrl->terminate()==kResultOk&&c->terminate()==kResultOk,"terminate");
 std::cout<<"PASS "<<(old?"P013 negative":"P016 positive")<<" context="<<mode<<" saved="<<expected<<" exact stereo PCM\n";return;
 }throw std::runtime_error("controller class");
 }throw std::runtime_error("audio class");
}
int main(int argc,char**argv){try{ck(argc==3,"old new");for(int i=0;i<3;i++){run(argv[1],true,i);run(argv[2],false,i);}std::cout<<"PASS controller display-only contract, stopped / playing / absent context\n";return 0;}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
