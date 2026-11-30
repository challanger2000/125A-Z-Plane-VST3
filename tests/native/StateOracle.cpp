// Public synthetic host state oracle. No original data.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <algorithm>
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
void run(const std::string& path,bool old){
 std::string error;auto module=Module::create(path,error);require(bool(module),"module open");
 HostApplication host;auto factory=module->getFactory();factory.setHostContext(&host);
 for(const auto& info:factory.classInfos()){
  if(info.category()!=kVstAudioEffectClass)continue;
  auto c=factory.createInstance<IComponent>(info.ID());require(bool(c),"component");require(c->initialize(&host)==kResultOk,"initialize");
  auto initial=save(*c);auto good=edit(xml(initial),"0.125");auto bad=encode("<ZPlaneState><PARAM id=\"morph\" value=\"0.9\"/></ZPlaneState>");
  if(old){require(load(*c,bad),"negative old wrapper unexpectedly rejects partial state");std::cout<<"Old wrapper accepted incomplete state as expected\n";require(c->terminate()==kResultOk,"terminate old");return;}
  require(load(*c,encode(good),true),"valid short-read state");const auto baseline=save(*c);
  require(xml(baseline).find("id=\"morph\"")!=std::string::npos,"saved morph");
  require(edit(xml(baseline),"0.125")==xml(baseline),"restored value differs");
  std::vector<std::vector<char>> negatives;
  negatives.push_back(bad);negatives.push_back(encode(edit(good,"nan")));negatives.push_back(encode(edit(good,"2")));
  negatives.push_back(encode(edit(good,"0.1junk")));
  auto duplicate=good;auto pos=duplicate.find("</ZPlaneState>");require(pos!=std::string::npos,"root close");duplicate.insert(pos,"<PARAM id=\"morph\" value=\"0.3\"/>");negatives.push_back(encode(duplicate));
  auto truncated=encode(good);truncated.pop_back();negatives.push_back(truncated);
  auto trailer=baseline;require(trailer.size()>23&&std::string(trailer.end()-15,trailer.end())=="JUCEPrivateData","private trailer");std::fill(trailer.end()-23,trailer.end()-15,char(0xff));negatives.push_back(trailer);
  negatives.push_back(std::vector<char>(1024*1024+1,'x'));
  negatives.push_back(encode(good+"<ZPlaneState/>"));
  negatives.push_back(encode(good+std::string("\0hidden",7)));
  negatives.push_back(encode(good+"garbage"));
  negatives.push_back(encode(good+"<!-- trailing -->"));
  // Legacy JUCE framing and trailing ordinary whitespace are valid.
  require(load(*c,encode(good+" \r\n\t"),true),"valid whitespace");
  require(save(*c)==baseline,"whitespace changed state");
  for(size_t i=0;i<negatives.size();++i){require(!load(*c,negatives[i]),"bad state accepted");require(save(*c)==baseline,"rejected state changed component");std::cout<<"PASS invalid state rollback "<<i<<"\n";}
  IAudioProcessor* proc=nullptr;require(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
  ProcessSetup setup{};setup.processMode=kRealtime;setup.sampleRate=192000;setup.symbolicSampleSize=kSample32;setup.maxSamplesPerBlock=64;
  require(proc->setupProcessing(setup)==kResultOk,"setup");
  require(proc->getTailSamples()==kInfiniteTail,"IIR tail advertised finite cutoff");
  proc->release();require(c->terminate()==kResultOk,"terminate");
  std::cout<<"PASS valid fragmented read, twelve rejected corrupt states and conservative IIR tail\n";return;
 }
 throw std::runtime_error("audio class absent");
}
}
void suffixNegative(const std::string& path){
 std::string err;auto module=Module::create(path,err);require(bool(module),"P018 module");
 HostApplication host;auto fac=module->getFactory();fac.setHostContext(&host);
 for(auto info:fac.classInfos())if(info.category()==kVstAudioEffectClass){
  auto c=fac.createInstance<IComponent>(info.ID());require(bool(c)&&c->initialize(&host)==kResultOk,"P018 init");
  auto good=edit(xml(save(*c)),"0.125");require(load(*c,encode(good+"<ZPlaneState/>")),"P018 second root negative not reproduced");
  auto other=edit(good,"0.375");require(load(*c,encode(other+std::string("\0hidden",7))),"P018 embedded terminator negative not reproduced");
  require(edit(xml(save(*c)),"0.375")==xml(save(*c)),"P018 bad state not applied");
  require(c->terminate()==kResultOk,"P018 terminate");std::cout<<"PASS P018 accepted both malformed suffixes (negative control)\n";return;
 }throw std::runtime_error("P018 class");
}
int main(int argc,char** argv){try{require(argc==4,"StateOracle old-P007 old-P018 new");run(argv[1],true);suffixNegative(argv[2]);run(argv[3],false);return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
