#include "DirectABI.h"
// Generic acceptance runner: references and the plugin are external inputs.
// CI exercises only a public synthetic fixture. Original-derived data is never committed.
#include "../../host/EngineABI.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <chrono>
#include <random>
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

constexpr std::array<double,9> rates{22050,32000,44100,48000,88200,96000,176400,192000,384000};
using State=std::array<unsigned char,zpStateCapacity>;
struct Direct{
 HMODULE dll{};const ZPApi* a{};
 explicit Direct(const std::filesystem::path& p){dll=LoadLibraryExW(p.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);check(dll!=nullptr,"load DSP");auto get=reinterpret_cast<ZPGetApi>(GetProcAddress(dll,"zp_get_api"));check(get!=nullptr,"ABI symbol");a=get();check(zpNative::compatible(a),"ABI");}
 ~Direct(){if(dll)FreeLibrary(dll);}
};
ZPControls fixture(unsigned f){ZPControls p{};p.filter=f;p.morph=p.resonance=.5f;p.mix=1;p.lfoRate=20;p.stepRate=40;const int dd[]={32,96,64,32,96,64};std::memcpy(p.dynamic,dd,sizeof dd);const int row[]={3,32,64,96,64};std::memcpy(p.designer[0],row,sizeof row);return p;}
unsigned stress(Direct& d,bool smoke){
 unsigned cases=0,failures=0;double worst=0;
 for(double rate:rates)for(unsigned f=1;f<=55;++f)for(int mode=0;mode<3;++mode){
  auto p=fixture(f);alignas(zpAlignment) State st{};check(d.a->prepare(st.data(),rate,&p)!=0,"stress prepare");
  std::mt19937 g(1234);float peak=0;bool failed=false;
  for(unsigned b=0;b<(smoke?96u:2048u);++b){
   std::array<float,32> l{},r{};for(unsigned i=0;i<32;++i)l[i]=b<64?float(int(g()%2001)-1000)*.00001f:0;
   if(mode==1){p.morph=float(b%2);p.resonance=float((b/2)%2);}
   if(mode==2){p.morph=float(g()%1001)/1000;p.resonance=float(g()%1001)/1000;if(f>=18&&f<=21)for(int& v:p.dynamic)v=g()%128;if(f==22)for(auto& row:p.designer){row[0]=g()%4;for(int j=1;j<5;++j)row[j]=g()%128;}}
   if(!d.a->process(st.data(),l.data(),r.data(),32,&p))failed=true;
   for(unsigned i=0;i<32;++i){if(!std::isfinite(l[i])||r[i]!=0||std::abs(l[i])>1)failed=true;peak=std::max(peak,std::abs(l[i]));}
  }
  ++cases;worst=std::max(worst,double(peak));if(failed){++failures;std::cout<<"FAIL stress rate="<<rate<<" filter="<<f<<" mode="<<mode<<" peak="<<peak<<std::endl;}
 }
 std::cout<<"STRESS cases="<<cases<<" failed="<<failures<<" max peak="<<worst<<std::endl;check(failures==0,"stress safety");return cases;
}
void pulses(Direct& d,bool smoke){
 unsigned cases=0;double minDelta=1;
 for(int phase=0;phase<32;++phase)for(int width:{1,2,4,8,16,32}){
  auto p=fixture(2);p.morph=.2f;alignas(64) State st[2]{};for(auto& s:st)check(d.a->prepare(s.data(),48000,&p)!=0,"pulse prepare");double peak=0;
  for(int i=0;i<2048;++i){float l[2],r[2]{};for(int k=0;k<2;++k){l[k]=smoke?.01f:(i==0?.02f:float(i%17-8)*.0001f);auto q=p;if(k&&i>=64+phase&&i<64+phase+width)q.morph=.8f;check(d.a->process(st[k].data(),l+k,r+k,1,&q)!=0,"pulse process");}peak=std::max(peak,std::abs(double(l[0])-l[1]));}
  check(peak>1e-8,"lost legal short pulse");minDelta=std::min(minDelta,peak);++cases;
 }
 std::cout<<"PASS "<<cases<<" pulse cases; min delta="<<minDelta<<std::endl;
}
void warm(Direct& d){
 auto p=fixture(17);p.mix=0;alignas(64) State st{};check(d.a->prepare(st.data(),44100,&p)!=0,"warm prepare");std::mt19937 g(1234);double peak=0;
 for(unsigned b=0;b<2048;++b){std::array<float,32> l{},r{},in{};for(unsigned i=0;i<32;++i)in[i]=l[i]=b<64?float(int(g()%2001)-1000)*.00001f:0;p.morph=float(b%2);p.resonance=float((b/2)%2);if(b==600)p.mix=1;check(d.a->process(st.data(),l.data(),r.data(),32,&p)!=0,"warm process");for(unsigned i=0;i<32;++i){check(std::isfinite(l[i])&&r[i]==0,"warm finite/isolation");if(b<600)check(l[i]==in[i],"warm dry mismatch");else peak=std::max(peak,std::abs(double(l[i])));}}
 check(peak<1,"warm peak");std::cout<<"PASS warm bypass dry exact; silent re-enable peak="<<peak<<std::endl;
}
ParamID idFor(const char* s){uint32 h=0;while(*s)h=h*31+unsigned(*s++);return h&0x7fffffffu;}
void add(ParameterChanges& q,ParamID id,int offset,double value){int32 ix=0,pt=0;auto* v=q.addParameterData(id,ix);check(v&&v->addPoint(offset,value,pt)==kResultOk,"queue");}
std::vector<double> timings;uint64_t samples=0;double maxError=0,maxPeak=0;unsigned deadlineMisses=0,denseOvers=0;
template<class M> void dense(const M& module,HostApplication& host,Direct& d,double rate,unsigned f,bool smoke){
 auto factory=module->getFactory();for(auto info:factory.classInfos()){if(info.category()!=kVstAudioEffectClass)continue;
 auto c=factory.createInstance<IComponent>(info.ID());check(bool(c)&&c->initialize(&host)==kResultOk,"init");IAudioProcessor* proc=nullptr;check(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
 auto p=fixture(f);alignas(64) State st{};check(d.a->prepare(st.data(),rate,&p)!=0,"direct prepare");
 auto x=xml(save(*c));edit(x,"filter",std::to_string(f));edit(x,"morph","0.5");edit(x,"res","0.5");edit(x,"mix","1");edit(x,"lfo_rate","20");edit(x,"step_rate","40");check(load(*c,encode(x)),"state");
 check(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
 ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=rate;setup.maxSamplesPerBlock=64;check(proc->setupProcessing(setup)==kResultOk&&c->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"active");
 std::mt19937 g(1234);ProcessContext ctx{};ctx.sampleRate=rate;ctx.state=ProcessContext::kPlaying;
 for(unsigned b=0;b<(smoke?8u:256u);++b){
  std::array<float,64> l{},r{},ol{},orr{},el{},er{};ParameterChanges q(2);
  for(unsigned i=0;i<64;++i){p.morph=float(g()%1025)/1024;p.resonance=float(g()%1025)/1024;l[i]=el[i]=b<32?float(int(g()%2001)-1000)*.00001f:0;add(q,idFor("morph"),i,p.morph);add(q,idFor("res"),i,p.resonance);check(d.a->process(st.data(),el.data()+i,er.data()+i,1,&p)!=0,"direct dense process");}
  Sample32* in[]{l.data(),r.data()},*out[]{ol.data(),orr.data()};AudioBusBuffers ib{},ob{};ib.numChannels=ob.numChannels=2;ib.channelBuffers32=in;ob.channelBuffers32=out;ProcessData data{};data.processMode=kRealtime;data.symbolicSampleSize=kSample32;data.numSamples=64;data.numInputs=data.numOutputs=1;data.inputs=&ib;data.outputs=&ob;data.inputParameterChanges=&q;ctx.projectTimeSamples=b*64;data.processContext=&ctx;
  auto t=std::chrono::steady_clock::now();auto status=proc->process(data);double ratio=std::chrono::duration<double>(std::chrono::steady_clock::now()-t).count()*rate/64;timings.push_back(ratio);if(ratio>1)++deadlineMisses;check(status==kResultOk,"dense host callback");
  for(unsigned i=0;i<64;++i){check(std::isfinite(ol[i])&&orr[i]==0,"dense finite/isolation");if(std::abs(ol[i])>1)++denseOvers;double err=std::abs(double(ol[i])-el[i]);if(err>2e-7+1e-5*std::abs(el[i])){std::cerr<<"rate "<<rate<<" filter "<<f<<" block "<<b<<" sample "<<i<<" got "<<ol[i]<<" expected "<<el[i]<<std::endl;throw std::runtime_error("dense PCM mismatch");}maxError=std::max(maxError,err);maxPeak=std::max(maxPeak,std::abs(double(ol[i])));samples+=2;}
 }
 check(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"stop");proc->release();check(c->terminate()==kResultOk,"terminate");return;
 }throw std::runtime_error("class");
}
}
int wmain(int argc,wchar_t**argv){try{
 check(argc==2||argc==3,"StressOracle bundle [smoke|remaining]");const std::string mode=argc==3?argv[2]:"full";check(mode=="full"||mode=="smoke"||mode=="remaining","unknown mode");bool smoke=mode=="smoke";std::filesystem::path bundle=std::filesystem::absolute(argv[1]);Direct d(bundle/L"Contents/x86_64-win/ZPlaneEngine.dll");if(mode=="remaining"){std::cout<<"DIAGNOSTIC ONLY: strict 1485-case stress omitted; prior headroom gate remains red, not waived"<<std::endl;}else stress(d,smoke);pulses(d,smoke);warm(d);
 std::string err;auto module=Module::create(utf8(bundle),err);check(bool(module),"VST3 open");HostApplication host;auto fac=module->getFactory();fac.setHostContext(&host);
 unsigned cases=0;for(double rate:rates)for(unsigned f=1;f<=55;++f){dense(module,host,d,rate,f,smoke);++cases;}
 std::sort(timings.begin(),timings.end());std::cout<<"PASS dense native host cases="<<cases<<" callbacks="<<timings.size()<<" compared stereo values="<<samples<<" max error="<<maxError<<" max peak="<<maxPeak<<std::endl;
 std::cout<<"UNPACED wall ratios p95="<<timings[timings.size()*95/100]<<" p99="<<timings[timings.size()*99/100]<<" max="<<timings.back()<<" deadline excursions="<<deadlineMisses<<" (not physical ASIO)"<<std::endl;if(denseOvers){std::cout<<"FAIL dense headroom scalar samples above 1 FS="<<denseOvers<<std::endl;return 1;}std::cout<<"PASS dense headroom scalar samples above 1 FS=0"<<std::endl;return 0;
 }catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}}
