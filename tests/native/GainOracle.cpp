// Independent exported VST3 gain transport / migration oracle; synthetic DSP only.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include <set>
#include <array>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <string>
using namespace Steinberg;using namespace Steinberg::Vst;using namespace VST3::Hosting;
void ck(bool b,const char* why){if(!b)throw std::runtime_error(why);}
ParamID idFor(const char* s){uint32 h=0;while(*s)h=h*31+unsigned(*s++);return h&0x7fffffffu;}
void add(ParameterChanges& q,const char* id,double v){int32 ix=0,pt=0;auto* p=q.addParameterData(idFor(id),ix);ck(p&&p->addPoint(0,v,pt)==kResultOk,"queue");}
std::vector<char> save(IComponent& c){MemoryStream s;ck(c.getState(&s)==kResultOk&&s.getSize()>9,"state");return {s.getData(),s.getData()+s.getSize()};}
std::string xml(const std::vector<char>& b){uint32 m,n;std::memcpy(&m,b.data(),4);std::memcpy(&n,b.data()+4,4);ck(m==0x21324356u&&n<b.size()-8,"state header");return std::string(b.data()+8,n);}
std::vector<char> encode(const std::string& x){std::vector<char>b(x.size()+9);uint32 m=0x21324356u,n=uint32(x.size());std::memcpy(b.data(),&m,4);std::memcpy(b.data()+4,&n,4);std::memcpy(b.data()+8,x.data(),x.size());return b;}
bool load(IComponent& c,std::vector<char> b){MemoryStream s(b.data(),b.size());return c.setState(&s)==kResultOk;}
std::pair<size_t,size_t> tag(const std::string& x,const std::string& id){auto p=x.find("id=\""+id+"\"");ck(p!=std::string::npos,"missing ID");auto a=x.rfind("<PARAM",p),b=x.find("/>",p);ck(a!=std::string::npos&&b!=std::string::npos,"tag");return {a,b+2};}
double value(const std::string& x,const std::string& id){auto [a,b]=tag(x,id);auto p=x.find("value=\"",a);ck(p!=std::string::npos&&p<b,"value");return std::stod(x.substr(p+7));}
std::string remove(std::string x,const std::string& id){auto [a,b]=tag(x,id);x.erase(a,b-a);return x;}
void render(IAudioProcessor& proc,float gain){
 std::array<float,64> l,r,ol{},orr{};l.fill(.25f);r.fill(-.125f);Sample32* in[]{l.data(),r.data()},*out[]{ol.data(),orr.data()};AudioBusBuffers ib{},ob{};ib.numChannels=ob.numChannels=2;ib.channelBuffers32=in;ob.channelBuffers32=out;
 ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.numSamples=64;d.numInputs=d.numOutputs=1;d.inputs=&ib;d.outputs=&ob;
 ck(proc.process(d)==kResultOk,"render");
 for(unsigned i=0;i<64;++i)ck(std::abs(ol[i]-.25f*gain)<1.e-7f&&std::abs(orr[i]+.125f*gain)<1.e-7f,"gain transport PCM");
}
int main(int argc,char**argv){try{
 ck(argc==2,"bundle");std::string error;auto m=Module::create(argv[1],error);ck(bool(m),"load");HostApplication host;auto fac=m->getFactory();fac.setHostContext(&host);
 for(auto info:fac.classInfos())if(info.category()==kVstAudioEffectClass){
  auto c=fac.createInstance<IComponent>(info.ID());ck(bool(c)&&c->initialize(&host)==kResultOk,"component init");
  bool checkedController=false;
  for(auto ci:fac.classInfos())if(ci.category()==kVstComponentControllerClass){
   auto ctrl=fac.createInstance<IEditController>(ci.ID());ck(bool(ctrl)&&ctrl->initialize(&host)==kResultOk,"controller init");
   IConnectionPoint *a=nullptr,*b=nullptr;
   ck(c->queryInterface(IConnectionPoint::iid,reinterpret_cast<void**>(&a))==kResultOk&&a&&ctrl->queryInterface(IConnectionPoint::iid,reinterpret_cast<void**>(&b))==kResultOk&&b,"connection points");
   const auto before=ctrl->getParameterCount();
   ck(a->connect(b)==kResultOk&&b->connect(a)==kResultOk,"connect");
   std::cout<<"Controller parameter count before connection="<<before<<" after="<<ctrl->getParameterCount()<<"\n";
   ck(ctrl->getParameterCount()==56,"56 connected parameter IDs");
   std::set<ParamID> actual;
   for(int32 i=0;i<ctrl->getParameterCount();++i){ParameterInfo p{};ck(ctrl->getParameterInfo(i,p)==kResultOk,"parameter info");ck(actual.insert(p.id).second,"duplicate ID");}
   std::set<ParamID> expected;
   for(auto id:{"filter","bypass","morph","res","mix","lfo_rate","lfo_depth","env_depth","step_rate","step_depth","input_gain","output_gain"})expected.insert(idFor(id));
   for(int i=0;i<8;++i)expected.insert(idFor(("step"+std::to_string(i)).c_str()));
   for(int i=0;i<6;++i)expected.insert(idFor(("dyn"+std::to_string(i)).c_str()));
   for(int i=0;i<6;++i)for(int j=0;j<5;++j)expected.insert(idFor(("designer"+std::to_string(i)+"_"+std::to_string(j)).c_str()));
   ck(expected.size()==56&&expected==actual,"all 56 exact parameter IDs");
   ck(b->disconnect(a)==kResultOk&&a->disconnect(b)==kResultOk,"disconnect");
   a->release();b->release();ck(ctrl->terminate()==kResultOk,"controller terminate");checkedController=true;break;
  }
  ck(checkedController,"controller missing");
  IAudioProcessor* proc=nullptr;ck(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
  ck(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
  ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=48000;setup.maxSamplesPerBlock=64;
  ck(proc->setupProcessing(setup)==kResultOk&&c->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"start");
  auto flush=[&](unsigned f,double morph,double mix,double in,double out,bool bypass){
   ParameterChanges q(6);add(q,"filter",f/55.);add(q,"morph",morph);add(q,"mix",mix);add(q,"input_gain",(in+96.)/108.);add(q,"output_gain",(out+96.)/108.);add(q,"bypass",bypass?1.:0.);
   ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.inputParameterChanges=&q;ck(proc->process(d)==kResultOk,"gain queue");
  };
  flush(1,.5,1,-20,-6,false);const auto trimmed=save(*c);auto x=xml(trimmed);
  ck(std::abs(value(x,"input_gain")+20.)<1.e-4&&std::abs(value(x,"output_gain")+6.)<1.e-4,"saved gains");
  const float ig=float(std::pow(10.,value(x,"input_gain")/20.)),og=float(std::pow(10.,value(x,"output_gain")/20.)),wet=.75f*ig*ig*og;
  render(*proc,wet);
  flush(1,.5,.5,-20,-6,false);render(*proc,.5f+.5f*wet);
  flush(1,.5,1,-20,-6,true);render(*proc,1.f);
  ck(proc->setProcessing(false)==kResultOk,"stop before recall");
  ck(load(*c,trimmed),"valid new recall");auto state=save(*c);ck(state==trimmed,"new state roundtrip");
  auto partial=remove(x,"output_gain");ck(!load(*c,encode(partial))&&save(*c)==trimmed,"partial new state rollback");
  auto legacy=remove(partial,"input_gain");ck(load(*c,encode(legacy)),"legacy migration");auto migrated=xml(save(*c));
  ck(value(migrated,"input_gain")==0.&&value(migrated,"output_gain")==0.&&value(migrated,"morph")==.5&&value(migrated,"filter")==1.,"legacy values");
  ck(proc->setProcessing(true)==kResultOk,"restart legacy");render(*proc,.75f);
  ck(proc->setProcessing(false)==kResultOk&&load(*c,trimmed)&&proc->setProcessing(true)==kResultOk,"restart trimmed");render(*proc,wet);
  ck(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"stop");
  proc->release();ck(c->terminate()==kResultOk,"terminate");std::cout<<"PASS exported VST3 gain transport, mix, bypass, legacy migration, rejected partial state and stop/recall PCM\n";return 0;
 }
 throw std::runtime_error("audio class");
}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
