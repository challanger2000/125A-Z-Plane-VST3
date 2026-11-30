// Generic acceptance runner: references and the plugin are external inputs.
// CI exercises only a public synthetic fixture. Original-derived data is never committed.
#include "LocalFixture.h"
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
using Audio=std::array<float,Frames*2>;
void check(bool b,const char* msg){if(!b)throw std::runtime_error(msg);}
std::string utf8(const std::filesystem::path& path){auto s=path.u8string();return {reinterpret_cast<const char*>(s.data()),s.size()};}
std::vector<char> save(IComponent& c){MemoryStream s;check(c.getState(&s)==kResultOk&&s.getSize()>9,"getState");return {s.getData(),s.getData()+s.getSize()};}
std::string xml(const std::vector<char>& b){uint32 m=0,n=0;std::memcpy(&m,b.data(),4);std::memcpy(&n,b.data()+4,4);check(m==0x21324356u&&n<b.size()-8,"state header");return {b.data()+8,n};}
std::vector<char> encode(const std::string& x){std::vector<char> b(x.size()+9);uint32 m=0x21324356u,n=uint32(x.size());std::memcpy(b.data(),&m,4);std::memcpy(b.data()+4,&n,4);std::memcpy(b.data()+8,x.data(),x.size());return b;}
void edit(std::string& x,const std::string& id,const std::string& value){auto p=x.find("id=\""+id+"\"");check(p!=std::string::npos,"parameter missing");auto a=x.rfind("<PARAM",p),b=x.find("/>",p);check(a!=std::string::npos&&b!=std::string::npos,"PARAM tag");auto v=x.find("value=\"",a);check(v!=std::string::npos&&v<b,"value missing");v+=7;auto z=x.find('"',v);check(z<b,"value end");x.replace(v,z-v,value);}
bool load(IComponent& c,std::vector<char> b){MemoryStream s(b.data(),b.size());return c.setState(&s)==kResultOk;}
double maximumError=0.;unsigned long long compared=0;
bool equivalent(float a,float b){return std::isfinite(a)&&std::isfinite(b)&&std::abs(double(a)-b)<=2.e-7+1.e-5*std::abs(double(b));}
void compare(const Audio& got,const Audio& expected,const char* stage){for(size_t i=0;i<got.size();++i){if(!equivalent(got[i],expected[i])){std::cerr<<"sample="<<i<<" got="<<got[i]<<" expected="<<expected[i]<<" stage="<<stage<<"\n";throw std::runtime_error("PCM mismatch");}maximumError=std::max(maximumError,std::abs(double(got[i])-expected[i]));++compared;}}
struct Direct{
 HMODULE dll{};const ZPApi* a{};
 explicit Direct(const std::filesystem::path& p){dll=LoadLibraryExW(p.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);check(dll!=nullptr,"load engine");auto get=reinterpret_cast<ZPGetApi>(GetProcAddress(dll,"zp_get_api"));check(get!=nullptr,"get ABI");a=get();check(a&&a->version==1&&a->size==sizeof(ZPApi)&&a->stateBytes>0&&a->stateBytes<=zpStateCapacity&&a->alignment>0&&zpAlignment%a->alignment==0&&a->prepare&&a->process&&a->response&&a->name,"ABI");}
 ~Direct(){if(dll)FreeLibrary(dll);}
 Audio render(double rate,const ZPControls& p){alignas(zpAlignment) std::array<unsigned char,zpStateCapacity> state{};check(a->prepare(state.data(),rate,&p)!=0,"native prepare");std::array<float,Frames> l{},r{};for(unsigned n=0;n<Frames;++n)input(n,l[n],r[n]);check(a->process(state.data(),l.data(),r.data(),Frames,&p)!=0,"native process");Audio out{};for(unsigned i=0;i<Frames;++i){out[2*i]=l[i];out[2*i+1]=r[i];}return out;}
};
Audio render(IAudioProcessor& proc,double rate,int block,int mode){Audio result{};ProcessContext ctx{};ctx.sampleRate=rate;ctx.state=ProcessContext::kPlaying;for(int pos=0;pos<int(Frames);pos+=block){const int n=std::min(block,int(Frames)-pos);std::array<float,128> l{},r{},ol{},orr{};for(int i=0;i<n;++i)input(pos+i,l[i],r[i]);Sample32* in[]{l.data(),r.data()},*out[]{ol.data(),orr.data()};AudioBusBuffers ib{},ob{};ib.numChannels=ob.numChannels=2;ib.channelBuffers32=in;ob.channelBuffers32=out;ProcessData d{};d.processMode=mode;d.symbolicSampleSize=kSample32;d.numSamples=n;d.numInputs=d.numOutputs=1;d.inputs=&ib;d.outputs=&ob;ctx.projectTimeSamples=pos;d.processContext=&ctx;check(proc.process(d)==kResultOk,"VST3 process");for(int i=0;i<n;++i){result[2*(pos+i)]=ol[i];result[2*(pos+i)+1]=orr[i];}}return result;}
template<class ModulePtr> void runCase(const ModulePtr& module,HostApplication& host,double rate,const ZPControls& p,const Audio& expected){auto factory=module->getFactory();for(const auto& info:factory.classInfos()){if(info.category()!=kVstAudioEffectClass)continue;auto c=factory.createInstance<IComponent>(info.ID());check(bool(c)&&c->initialize(&host)==kResultOk,"component initialize");IAudioProcessor* proc=nullptr;check(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor interface");bool active=false,processing=false;
 try{auto x=xml(save(*c));edit(x,"filter",std::to_string(p.filter));edit(x,"morph",std::to_string(p.morph));edit(x,"res",std::to_string(p.resonance));edit(x,"mix",std::to_string(p.mix));check(load(*c,encode(x)),"recall filter state");check(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus activation");ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=rate;setup.maxSamplesPerBlock=128;check(proc->setupProcessing(setup)==kResultOk,"setup");check(c->setActive(true)==kResultOk,"activate");active=true;check(proc->setProcessing(true)==kResultOk,"start");processing=true;compare(render(*proc,rate,127,kRealtime),expected,"VST3 realtime 127");check(proc->setProcessing(false)==kResultOk,"stop/reset");processing=false;check(proc->setProcessing(true)==kResultOk,"restart");processing=true;compare(render(*proc,rate,17,kRealtime),expected,"VST3 reset / 17");check(proc->setProcessing(false)==kResultOk,"stop");processing=false;check(c->setActive(false)==kResultOk,"deactivate");active=false;setup.processMode=kOffline;check(proc->setupProcessing(setup)==kResultOk,"offline setup");check(c->setActive(true)==kResultOk,"offline activate");active=true;check(proc->setProcessing(true)==kResultOk,"offline start");processing=true;compare(render(*proc,rate,64,kOffline),expected,"VST3 offline 64");check(proc->setProcessing(false)==kResultOk,"offline stop");processing=false;check(c->setActive(false)==kResultOk,"offline deactivate");active=false;proc->release();proc=nullptr;check(c->terminate()==kResultOk,"terminate");return;}catch(...){if(proc){if(processing)proc->setProcessing(false);if(active)c->setActive(false);proc->release();c->terminate();}throw;}}
 throw std::runtime_error("audio module not found");}
}
int wmain(int argc,wchar_t**argv){try{check(argc==3,"PrivateOracle bundle reference.f32");std::filesystem::path bundle=std::filesystem::absolute(argv[1]);std::ifstream ref(std::filesystem::path(argv[2]),std::ios::binary);check(bool(ref),"reference open");Direct native(bundle/L"Contents/x86_64-win/ZPlaneEngine.dll");std::string error;auto module=Module::create(utf8(bundle),error);if(!module)std::cerr<<error<<"\n";check(bool(module),"VST3 load");HostApplication host;auto factory=module->getFactory();factory.setHostContext(&host);unsigned cases=0;std::array<bool,56> detectedDry{};for(double rate:Rates)for(unsigned f=0;f<=55;++f){const char* name=native.a->name(f);check(name&&*name,"filter name");for(unsigned pr=0;pr<Profiles;++pr){auto p=fixture(f,pr);Audio expected{};ref.read(reinterpret_cast<char*>(expected.data()),sizeof(expected));check(bool(ref),"reference truncated");std::cout<<"CASE "<<cases+1<<" rate="<<rate<<" filter="<<f<<" "<<name<<" profile="<<pr<<std::endl;for(unsigned n=0;n<Frames;++n){float l,r;input(n,l,r);if(!equivalent(l,expected[2*n])||!equivalent(r,expected[2*n+1]))detectedDry[f]=true;}
 compare(native.render(rate,p),expected,"native DLL");runCase(module,host,rate,p,expected);++cases;} }
 char extra;check(!ref.get(extra)&&ref.eof(),"reference extra data");for(unsigned i=1;i<=55;++i)check(detectedDry[i],"dry replacement negative control not detected for one filter");Audio dry{};for(unsigned i=0;i<Frames;++i)input(i,dry[2*i],dry[2*i+1]);for(double rate:Rates){auto p=fixture(22,1);p.mix=0;compare(native.render(rate,p),dry,"native dry");runCase(module,host,rate,p,dry);}std::cout<<"PASS "<<cases<<" filter/rate/profile cases; 4 additional dry cases; compared stereo values="<<compared<<" max abs error="<<maximumError<<"; dry substitution detected for all 55 active filters\n";return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
