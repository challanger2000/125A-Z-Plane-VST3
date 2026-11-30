// Generic acceptance runner: references and the plugin are external inputs.
// CI exercises only a public synthetic fixture. Original-derived data is never committed.
#include "ModFixture.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <chrono>
#include <iomanip>
#include <sstream>
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace VST3::Hosting;

namespace {
void check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
std::string utf8(const std::filesystem::path& path){auto s=path.u8string();return {reinterpret_cast<const char*>(s.data()),s.size()};}
std::vector<char> save(IComponent& c){MemoryStream s;check(c.getState(&s)==kResultOk&&s.getSize()>9,"getState");return {s.getData(),s.getData()+s.getSize()};}
std::string xml(const std::vector<char>& b){uint32 m=0,n=0;std::memcpy(&m,b.data(),4);std::memcpy(&n,b.data()+4,4);check(m==0x21324356u&&n<b.size()-8,"state header");return {b.data()+8,n};}
std::vector<char> encode(const std::string& x){std::vector<char> b(x.size()+9);uint32 m=0x21324356u,n=uint32(x.size());std::memcpy(b.data(),&m,4);std::memcpy(b.data()+4,&n,4);std::memcpy(b.data()+8,x.data(),x.size());return b;}
void edit(std::string& x,const std::string& id,const std::string& value){auto p=x.find("id=\""+id+"\"");check(p!=std::string::npos,"parameter missing");auto a=x.rfind("<PARAM",p),b=x.find("/>",p);check(a!=std::string::npos&&b!=std::string::npos,"PARAM tag");auto v=x.find("value=\"",a);check(v!=std::string::npos&&v<b,"value missing");v+=7;auto z=x.find('"',v);check(z<b,"value end");x.replace(v,z-v,value);}
bool load(IComponent& c,std::vector<char> b){MemoryStream s(b.data(),b.size());return c.setState(&s)==kResultOk;}

using Stereo=std::vector<std::array<float,2>>;
struct Direct {
 HMODULE dll{};const ZPApi* a{};
 explicit Direct(const std::filesystem::path& p){dll=LoadLibraryExW(p.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);check(dll!=nullptr,"load DSP");auto get=reinterpret_cast<ZPGetApi>(GetProcAddress(dll,"zp_get_api"));check(get!=nullptr,"ABI symbol");a=get();check(a&&a->version==1&&a->size==sizeof(ZPApi)&&a->stateBytes>0&&a->stateBytes<=zpStateCapacity&&a->alignment>0&&zpAlignment%a->alignment==0&&a->prepare&&a->process,"ABI");}
 ~Direct(){if(dll)FreeLibrary(dll);}
 Stereo render(double rate,const ZPControls& p){
  alignas(zpAlignment) std::array<unsigned char,zpStateCapacity> state{};
  check(a->prepare(state.data(),rate,&p)!=0,"DSP prepare");unsigned n=unsigned(rate*.25);Stereo out(n);
  for(unsigned pos=0;pos<n;){unsigned b=std::min(127u,n-pos);std::array<float,127> l{},r{};for(unsigned i=0;i<b;i++)modInput(pos+i,rate,l[i],r[i]);check(a->process(state.data(),l.data(),r.data(),b,&p)!=0,"DSP process");for(unsigned i=0;i<b;i++)out[pos+i]={l[i],r[i]};pos+=b;}return out;
 }
};
double maxerr=0,maximumCallback=0;uint64_t comparisons=0,sparse=0,deadlines=0,callbacks=0;
bool equal(float a,float b){return std::isfinite(a)&&std::isfinite(b)&&std::abs(double(a)-b)<=2.e-7+1.e-5*std::abs(double(b));}
void cmp(float a,float b,unsigned n,const char* stage){if(!equal(a,b)){std::cerr<<"sample="<<n<<" got="<<a<<" expected="<<b<<" stage="<<stage<<"\n";throw std::runtime_error("modulation PCM mismatch");}maxerr=std::max(maxerr,std::abs(double(a)-b));++comparisons;}
ParamID idFor(const std::string& id){uint32 h=0;for(unsigned char c:id)h=h*31+c;return h&0x7fffffffu;}
struct Field {std::string id;float value,lo,hi;};
std::vector<Field> fields(const ZPControls& p){
 std::vector<Field> v{{"filter",float(p.filter),0,55},{"bypass",0,0,1},{"morph",p.morph,0,1},{"res",p.resonance,0,1},{"mix",p.mix,0,1},{"lfo_rate",p.lfoRate,.01f,20},{"lfo_depth",p.lfoDepth,0,1},{"env_depth",p.envDepth,0,1},{"step_rate",p.stepRate,.1f,40},{"step_depth",p.stepDepth,0,1}};
 for(int i=0;i<8;i++)v.push_back({"step"+std::to_string(i),p.steps[i],0,1});return v;
}
void render(IAudioProcessor& proc,double rate,int block,const Stereo& expected){
 ProcessContext ctx{};ctx.sampleRate=rate;ctx.state=ProcessContext::kPlaying;int count=int(expected.size());
 for(int pos=0;pos<count;pos+=block){const int n=std::min(block,count-pos);std::array<float,128> l{},r{},ol{},orr{};for(int i=0;i<n;++i)modInput(unsigned(pos+i),rate,l[i],r[i]);Sample32* in[]{l.data(),r.data()},*out[]{ol.data(),orr.data()};AudioBusBuffers ib{},ob{};ib.numChannels=ob.numChannels=2;ib.channelBuffers32=in;ob.channelBuffers32=out;ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.numSamples=n;d.numInputs=d.numOutputs=1;d.inputs=&ib;d.outputs=&ob;ctx.projectTimeSamples=pos;d.processContext=&ctx;
 auto start=std::chrono::steady_clock::now();auto status=proc.process(d);double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();maximumCallback=std::max(maximumCallback,us);++callbacks;if(us>n*1.e6/rate)++deadlines;check(status==kResultOk,"VST3 process");
 for(int i=0;i<n;++i){cmp(ol[i],expected[pos+i][0],pos+i,"VST3 left");cmp(orr[i],expected[pos+i][1],pos+i,"VST3 right");}
 }
}
template<class ModulePtr> void runCase(const ModulePtr& module,HostApplication& host,double rate,const ZPControls& p,const Stereo& expected){
 auto factory=module->getFactory();for(const auto& info:factory.classInfos()){if(info.category()!=kVstAudioEffectClass)continue;
 auto c=factory.createInstance<IComponent>(info.ID());check(bool(c)&&c->initialize(&host)==kResultOk,"initialize");
 IAudioProcessor* proc=nullptr;check(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");bool active=false,processing=false;
 try{
  const auto fs=fields(p);auto x=xml(save(*c));for(auto& f:fs){std::ostringstream s;s<<std::setprecision(9)<<f.value;edit(x,f.id,s.str());}check(load(*c,encode(x)),"modulation state restore");
  check(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
  ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=rate;setup.maxSamplesPerBlock=128;
  check(proc->setupProcessing(setup)==kResultOk&&c->setActive(true)==kResultOk,"setup");active=true;check(proc->setProcessing(true)==kResultOk,"start");processing=true;
  render(*proc,rate,127,expected);
  // A deliberately different valid project state makes a missing queue update observable.
  auto altered=xml(save(*c));edit(altered,"filter","0");edit(altered,"morph","0.125");edit(altered,"res","0.75");edit(altered,"mix","0.25");edit(altered,"lfo_rate","0.5");edit(altered,"lfo_depth","0.1");edit(altered,"env_depth","0.1");edit(altered,"step_rate","2");edit(altered,"step_depth","0.1");for(int i=0;i<8;++i)edit(altered,"step"+std::to_string(i),"0.55");
  check(proc->setProcessing(false)==kResultOk,"stop");processing=false;check(load(*c,encode(altered)),"alter state");
  ParameterChanges changes(32);for(auto& f:fs){int32 ix=0,point=0;auto* q=changes.addParameterData(idFor(f.id),ix);check(q&&q->addPoint(0,(f.value-f.lo)/(f.hi-f.lo),point)==kResultOk,"automation queue");}
  ProcessData flush{};flush.processMode=kRealtime;flush.symbolicSampleSize=kSample32;flush.inputParameterChanges=&changes;check(proc->process(flush)==kResultOk,"flush");
  auto saved=xml(save(*c));for(auto& f:fs){auto at=saved.find("id=\""+f.id+"\"");check(at!=std::string::npos,"save id");auto begin=saved.rfind("<PARAM",at),v=saved.find("value=\"",begin);check(v!=std::string::npos,"save value");v+=7;float got=std::stof(saved.substr(v,saved.find('"',v)-v));if(std::abs(got-f.value)>4.e-6f){std::cerr<<"param "<<f.id<<" got="<<got<<" expected="<<f.value<<"\n";throw std::runtime_error("automation recall mismatch");}}
  // Re-activation prepares the actual DSP from the automated values.
  check(c->setActive(false)==kResultOk,"deactivate");active=false;check(c->setActive(true)==kResultOk,"reactivate");active=true;check(proc->setProcessing(true)==kResultOk,"restart");processing=true;
  render(*proc,rate,64,expected);
  check(proc->setProcessing(false)==kResultOk,"stop");processing=false;check(c->setActive(false)==kResultOk,"deactivate");active=false;proc->release();proc=nullptr;check(c->terminate()==kResultOk,"terminate");return;
 }catch(...){if(proc){if(processing)proc->setProcessing(false);if(active)c->setActive(false);proc->release();c->terminate();}throw;}
 }throw std::runtime_error("no component");
}
}
int wmain(int argc,wchar_t**argv){try{
 check(argc==3,"ModulationOracle bundle reference.f32");std::filesystem::path bundle=std::filesystem::absolute(argv[1]);std::ifstream ref(std::filesystem::path(argv[2]),std::ios::binary);check(bool(ref),"reference open");
 Direct native(bundle/L"Contents/x86_64-win/ZPlaneEngine.dll");std::string error;auto module=Module::create(utf8(bundle),error);if(!module)std::cerr<<error<<"\n";check(bool(module),"VST3 load");HostApplication host;auto factory=module->getFactory();factory.setHostContext(&host);
 unsigned cases=0;for(double rate:Rates)for(unsigned f=0;f<=55;++f)for(unsigned m=0;m<Modes;++m){
  auto p=modFixture(f,m);std::cout<<"CASE "<<cases+1<<" rate="<<rate<<" filter="<<f<<" mode="<<m<<std::endl;auto actual=native.render(rate,p);
  for(unsigned n=0;n<actual.size();++n)if(checkpoint(n,unsigned(actual.size()))){std::array<float,2> expected{};ref.read(reinterpret_cast<char*>(expected.data()),sizeof(expected));check(bool(ref),"reference truncated");for(int ch=0;ch<2;ch++){cmp(actual[n][ch],expected[ch],n,"independent checkpoint");++sparse;}}
  runCase(module,host,rate,p,actual);++cases;
 }
 char extra;check(!ref.get(extra)&&ref.eof(),"unexpected reference bytes");
 std::cout<<"PASS "<<cases<<" modulation cases; "<<comparisons<<" compared stereo values (including "<<sparse<<" independent checkpoint values), max abs error="<<maxerr<<"\n";
 std::cout<<"Unpaced callback timing: callbacks="<<callbacks<<" deadline excursions="<<deadlines<<" max us="<<maximumCallback<<" (not physical ASIO)\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
