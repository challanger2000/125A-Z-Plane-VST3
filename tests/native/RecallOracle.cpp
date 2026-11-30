// P011 native deterministic re-entrant host recall and exact stream-transfer oracle.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace VST3::Hosting;
namespace {
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
struct ShortStream:MemoryStream{
 using MemoryStream::MemoryStream;
 tresult PLUGIN_API read(void* b,int32 n,int32* r)override{return MemoryStream::read(b,std::min<int32>(n,7),r);}
};
std::vector<char> save(IComponent& c){MemoryStream stream;require(c.getState(&stream)==kResultOk,"save");require(stream.getSize()>9,"state size");return {stream.getData(),stream.getData()+stream.getSize()};}
std::string xml(const std::vector<char>& state){uint32 magic=0,n=0;std::memcpy(&magic,state.data(),4);std::memcpy(&n,state.data()+4,4);require(magic==0x21324356u&&n<state.size()-8,"state XML header");return std::string(state.data()+8,n);}
std::vector<char> encode(const std::string& xml){std::vector<char> b(xml.size()+9);uint32 magic=0x21324356u,n=uint32(xml.size());std::memcpy(b.data(),&magic,4);std::memcpy(b.data()+4,&n,4);std::memcpy(b.data()+8,xml.data(),xml.size());return b;}
std::string edit(std::string x,const std::string& value){auto id=x.find("id=\"morph\"");require(id!=std::string::npos,"morph ID");auto begin=x.rfind("<PARAM",id),end=x.find("/>",id);require(begin!=std::string::npos&&end!=std::string::npos,"parameter tag");auto a=x.find("value=\"",begin);require(a!=std::string::npos&&a<end,"value");a+=7;auto z=x.find('"',a);require(z<end,"value end");x.replace(a,z-a,value);return x;}
bool load(IComponent& c,std::vector<char> b,bool shortRead=false){if(shortRead){ShortStream s(b.data(),b.size());return c.setState(&s)==kResultOk;}MemoryStream s(b.data(),b.size());return c.setState(&s)==kResultOk;}

struct ShortWrite:MemoryStream{
 tresult PLUGIN_API write(void* b,int32 n,int32* r)override{
  return MemoryStream::write(b,std::min<int32>(n,7),r);
 }
};
struct RecallQueue:ParameterChanges{
 IComponent& component;std::vector<char> state;bool called=false,accepted=false;
 RecallQueue(IComponent& c,std::vector<char> s):ParameterChanges(2),component(c),state(std::move(s)){}
 int32 PLUGIN_API getParameterCount()override{
  if(!called){called=true;accepted=load(component,state);}
  return ParameterChanges::getParameterCount();
 }
};
constexpr ParamID filter=872991608u,morph=104083720u;
void add(ParameterChanges& c,ParamID id,double value){
 int32 index=0,point=0;auto* q=c.addParameterData(id,index);require(q&&q->addPoint(0,value,point)==kResultOk,"queue");
}
void run(const std::string& path,bool old){
 std::string error;auto module=Module::create(path,error);require(bool(module),"module open");
 HostApplication host;auto factory=module->getFactory();factory.setHostContext(&host);
 for(const auto& info:factory.classInfos()){
  if(info.category()!=kVstAudioEffectClass)continue;
  auto c=factory.createInstance<IComponent>(info.ID());require(bool(c)&&c->initialize(&host)==kResultOk,"component initialization");
  auto recalled=encode(edit(xml(save(*c)),"0.125"));
  ShortWrite shortWrite;const auto shortResult=c->getState(&shortWrite);
  require(shortWrite.getSize()==7,"short write not exercised");
  require(old?shortResult==kResultOk:shortResult!=kResultOk,"short transfer status incorrect");
  std::cout<<(old?"OLD erroneously accepts short write":"PASS short write rejected")<<"\n";
  IAudioProcessor* proc=nullptr;require(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
  require(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
  ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=48000.;setup.maxSamplesPerBlock=64;
  require(proc->setupProcessing(setup)==kResultOk&&c->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"setup");
  RecallQueue stale(*c,recalled);add(stale,filter,1./55.);add(stale,morph,1.);
  ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.inputParameterChanges=&stale;
  require(proc->process(d)==kResultOk&&stale.called&&stale.accepted,"re-entrant valid recall");
  const auto saved=xml(save(*c));
  require(edit(saved,old?"1.0":"0.125")==saved || (old&&edit(saved,"1")==saved),"stale queue recall value mismatch");
  std::array<float,64> l,r,ol{},orr{};l.fill(.5f);r.fill(-.25f);
  Sample32* in[]{l.data(),r.data()},*out[]{ol.data(),orr.data()};
  AudioBusBuffers input{},output{};input.numChannels=output.numChannels=2;input.channelBuffers32=in;output.channelBuffers32=out;
  d.inputParameterChanges=nullptr;d.numSamples=64;d.numInputs=d.numOutputs=1;d.inputs=&input;d.outputs=&output;
  require(proc->process(d)==kResultOk,"audio after recall");
  for(int i=0;i<64;++i)require(ol[i]==(old?.25f:.5f)&&orr[i]==(old?-.125f:-.25f),"post-recall PCM");
  if(!old){
   ParameterChanges fresh(2);add(fresh,filter,1./55.);add(fresh,morph,1.);
   d.inputParameterChanges=&fresh;require(proc->process(d)==kResultOk,"new queue after recall");
   for(int i=0;i<64;++i)require(ol[i]==.25f&&orr[i]==-.125f,"fresh automation rejected");
  }
  std::cout<<(old?"OLD stale queue overwrote recall and changed PCM":"PASS stale queue discarded, recall PCM preserved, fresh queue accepted")<<"\n";
  require(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"deactivate");
  proc->release();require(c->terminate()==kResultOk,"terminate");return;
 }
 throw std::runtime_error("audio class absent");
}
}
int main(int argc,char** argv){try{require(argc==3,"RecallOracle old new");run(argv[1],true);run(argv[2],false);return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
