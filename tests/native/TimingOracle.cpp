#include "DirectABI.h"
// Generic acceptance runner: references and the plugin are external inputs.
// CI exercises only a public synthetic fixture. Original-derived data is never committed.
#include "../../host/EngineABI.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <chrono>
#include <random>
#include <memory>
#include <iomanip>
#include <numeric>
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

using State=std::array<unsigned char,zpStateCapacity>;
struct Direct{
 HMODULE dll{};const ZPApi* a{};
 explicit Direct(const std::filesystem::path& p){dll=LoadLibraryExW(p.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);check(dll!=nullptr,"load DSP");auto get=reinterpret_cast<ZPGetApi>(GetProcAddress(dll,"zp_get_api"));check(get!=nullptr,"ABI symbol");a=get();check(zpNative::compatible(a),"ABI");}
 ~Direct(){if(dll)FreeLibrary(dll);}
};
ZPControls fixture(unsigned f){ZPControls p{};p.filter=f;p.morph=p.resonance=.5f;p.mix=1;p.lfoRate=20;p.stepRate=40;const int dd[]={32,96,64,32,96,64};std::memcpy(p.dynamic,dd,sizeof dd);const int row[]={3,32,64,96,64};std::memcpy(p.designer[0],row,sizeof row);return p;}
ParamID idFor(const char* s){uint32 h=0;while(*s)h=h*31+unsigned(*s++);return h&0x7fffffffu;}
void add(ParameterChanges& q,ParamID id,int offset,double value){int32 ix=0,pt=0;auto* v=q.addParameterData(id,ix);check(v&&v->addPoint(offset,value,pt)==kResultOk,"queue");}

// The same six rates / 55 filters and seed as the previous dense stress.
// Profiled and wall-only passes start with freshly prepared identical state.
// Windows cycle counts are reported as counts, NEVER converted to seconds.
constexpr double rates[]{44100,48000,88200,96000,176400,192000};
using Clock=std::chrono::steady_clock;
double us(Clock::duration d){return std::chrono::duration<double,std::micro>(d).count();}
uint64_t cycles(){ULONG64 n=0;check(QueryThreadCycleTime(GetCurrentThread(),&n)!=0,"QueryThreadCycleTime");return n;}
uint64_t thread100ns(){FILETIME a{},b{},k{},u{};check(GetThreadTimes(GetCurrentThread(),&a,&b,&k,&u)!=0,"GetThreadTimes");return (uint64_t(k.dwHighDateTime)<<32)+k.dwLowDateTime+(uint64_t(u.dwHighDateTime)<<32)+u.dwLowDateTime;}
struct Sample{double wall{},late{},complete{};uint64_t cycles{};};
double quant(std::vector<double> a,double q){std::sort(a.begin(),a.end());return a[std::min(a.size()-1,size_t(q*a.size()))];}
void calibration(){
 std::vector<double> w,wp,cy;w.reserve(10000);wp.reserve(10000);cy.reserve(10000);
 for(int i=0;i<10000;++i){auto t=Clock::now();auto e=Clock::now();w.push_back(us(e-t));auto c=cycles();t=Clock::now();e=Clock::now();wp.push_back(us(e-t));cy.push_back(double(cycles()-c));}
 auto c=cycles();auto t=Clock::now();Sleep(4);auto e=Clock::now();auto sleepCycles=cycles()-c;double sleepWall=us(e-t);
 c=cycles();t=Clock::now();while(us(Clock::now()-t)<4000){}e=Clock::now();auto busyCycles=cycles()-c;
 std::cout<<"CAL empty wall median_us="<<quant(w,.5)<<" p99_us="<<quant(w,.99)<<" profiled wall median_us="<<quant(wp,.5)<<" cycle_bracket median_cycles="<<quant(cy,.5)<<" p99_cycles="<<quant(cy,.99)<<"\n";
 std::cout<<"CAL sleep wall_us="<<sleepWall<<" cycles="<<sleepCycles<<" busy wall_us="<<us(e-t)<<" cycles="<<busyCycles<<"\n";
 check(sleepWall>=3000&&busyCycles>sleepCycles,"calibration failed to distinguish wait from computation");
}
struct Timer{
 HANDLE h=CreateWaitableTimerExW(nullptr,nullptr,0x00000002,TIMER_ALL_ACCESS);
 Timer(){check(h!=nullptr,"high resolution waitable timer unavailable");}
 ~Timer(){CloseHandle(h);}
 void wait(Clock::time_point deadline){
  for(;;){double remaining=us(deadline-Clock::now());if(remaining<=0)return;LARGE_INTEGER due{};due.QuadPart=-std::max<int64_t>(1,int64_t(remaining*10));
   check(SetWaitableTimer(h,&due,0,nullptr,nullptr,FALSE)!=0,"set timer");check(WaitForSingleObject(h,INFINITE)==WAIT_OBJECT_0,"wait timer");}
 }
};
struct Prepared{
 std::array<float,64> l{},r{},ol{},orr{},el{},er{};
 ParameterChanges q{2};
 Sample32* in[2]{l.data(),r.data()},*out[2]{ol.data(),orr.data()};
 AudioBusBuffers ib{},ob{};ProcessContext ctx{};ProcessData data{};
 Prepared(double rate,unsigned b){ib.numChannels=ob.numChannels=2;ib.channelBuffers32=in;ob.channelBuffers32=out;ctx.sampleRate=rate;ctx.state=ProcessContext::kPlaying;ctx.projectTimeSamples=b*64;data.processMode=kRealtime;data.symbolicSampleSize=kSample32;data.numSamples=64;data.numInputs=data.numOutputs=1;data.inputs=&ib;data.outputs=&ob;data.inputParameterChanges=&q;data.processContext=&ctx;}
};
struct Instance{
 IPtr<IComponent> c;
 IAudioProcessor* proc=nullptr;
 std::vector<std::unique_ptr<Prepared>> blocks;
 std::vector<std::array<ZPControls,64>> directControls;
 std::vector<std::array<float,64>> directInput;
 ~Instance(){if(proc){proc->setProcessing(false);c->setActive(false);proc->release();}if(c)c->terminate();}
};
uint64_t hashPCM(uint64_t h,float v){uint32_t x;std::memcpy(&x,&v,4);for(int i=0;i<4;++i){h^=(x>>(8*i))&255;h*=1099511628211ULL;}return h;}
template<class M> uint64_t measure(const M& module,HostApplication& host,Direct& d,std::ostream& csv,double rate,const std::vector<unsigned>& filters,bool profile,bool paced,bool moderate,unsigned count,bool split=false){
 auto factory=module->getFactory();std::vector<std::unique_ptr<Instance>> instances;
 for(unsigned f:filters){
  auto inst=std::make_unique<Instance>();
  for(auto info:factory.classInfos())if(info.category()==kVstAudioEffectClass){inst->c=factory.template createInstance<IComponent>(info.ID());break;}
  check(bool(inst->c)&&inst->c->initialize(&host)==kResultOk,"init");
  check(inst->c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&inst->proc))==kResultOk&&inst->proc,"processor");
  auto p=fixture(f);if(moderate){p.lfoDepth=.15f;p.envDepth=.1f;p.stepDepth=.1f;for(int i=0;i<8;++i)p.steps[i]=float(i)/7;}
  alignas(64) State st{};check(d.a->prepare(st.data(),rate,&p)!=0,"direct prepare");
  auto x=xml(save(*inst->c));edit(x,"filter",std::to_string(f));edit(x,"morph","0.5");edit(x,"res","0.5");edit(x,"mix","1");edit(x,"lfo_rate","20");edit(x,"step_rate","40");
  if(moderate){edit(x,"lfo_depth","0.15");edit(x,"env_depth","0.1");edit(x,"step_depth","0.1");for(int i=0;i<8;++i)edit(x,"step"+std::to_string(i),std::to_string(p.steps[i])); // use actual restored values in direct reference
   for(int i=0;i<8;++i)p.steps[i]=std::stof(std::to_string(p.steps[i]));check(d.a->prepare(st.data(),rate,&p)!=0,"moderate prepare");}
  check(load(*inst->c,encode(x)),"state");check(inst->c->activateBus(kAudio,kInput,0,true)==kResultOk&&inst->c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
  ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=rate;setup.maxSamplesPerBlock=64;
  check(inst->proc->setupProcessing(setup)==kResultOk&&inst->c->setActive(true)==kResultOk&&inst->proc->setProcessing(true)==kResultOk,"active");
  std::mt19937 g(1234);inst->blocks.reserve(count);if(split){inst->directControls.resize(count);inst->directInput.resize(count);}
  for(unsigned b=0;b<count;++b){
   auto v=std::make_unique<Prepared>(rate,b);
   for(unsigned i=0;i<64;++i){
    if(!moderate||i==0){p.morph=float(g()%1025)/1024;p.resonance=float(g()%1025)/1024;add(v->q,idFor("morph"),i,p.morph);add(v->q,idFor("res"),i,p.resonance);}
    v->l[i]=v->el[i]=(!moderate&&b>=32)?0:float(int(g()%2001)-1000)*.00001f;
    if(split){inst->directControls[b][i]=p;inst->directInput[b][i]=v->l[i];}
    check(d.a->process(st.data(),v->el.data()+i,v->er.data()+i,1,&p)!=0,"reference");
   }
   inst->blocks.push_back(std::move(v));
  }
  instances.push_back(std::move(inst));
 }
 std::unique_ptr<Timer> timer;if(paced)timer=std::make_unique<Timer>();
 std::vector<Sample> samples(count);std::vector<tresult> statuses(count*instances.size());
 const double budget=64e6/rate;
 auto epoch=Clock::now()+std::chrono::milliseconds(20);
 auto cpu0=thread100ns();
 for(unsigned b=0;b<count;++b){
  auto scheduled=epoch+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double,std::micro>(b*budget));
  if(timer)timer->wait(scheduled);
  const uint64_t c0=profile?cycles():0;
  auto t=Clock::now();
  for(size_t j=0;j<instances.size();++j){auto& i=*instances[j];statuses[b*instances.size()+j]=i.proc->process(i.blocks[b]->data);}
  auto end=Clock::now();
  auto c1=profile?cycles():0;
  samples[b]={us(end-t),paced?us(t-scheduled):0.,paced?us(end-scheduled):us(end-t),c1-c0};
 }
 auto cpu1=thread100ns();
 uint64_t hash=14695981039346656037ULL;double peak=0,error=0;std::vector<double> wall,cycle;
 unsigned misses=0,periodMiss=0;double worstLate=0;
 for(unsigned b=0;b<count;++b){
  auto a=samples[b];wall.push_back(a.wall);cycle.push_back(double(a.cycles));misses+=a.wall>budget;periodMiss+=a.complete>budget;worstLate=std::max(worstLate,a.late);
  csv<<(split?(moderate?"split-host-moderate":"split-host-dense"):(paced?(moderate?"paced-moderate":"paced-dense"):(profile?"profiled":"wall-only")))<<','<<rate<<','<<filters.front()<<','<<filters.size()<<','<<b<<','<<budget<<','<<a.wall<<','<<a.cycles<<','<<a.late<<','<<a.complete<<"\n";
  for(size_t j=0;j<instances.size();++j){
   check(statuses[b*instances.size()+j]==kResultOk,"process status");auto& v=*instances[j]->blocks[b];
   for(unsigned k=0;k<64;++k){check(std::isfinite(v.ol[k])&&v.orr[k]==0&&std::abs(v.ol[k])<=1,"finite stereo/isolation");
    auto diff=std::abs(double(v.ol[k])-v.el[k]);check(diff<=2e-7+1e-5*std::abs(v.el[k]),"PCM differs from direct reference");error=std::max(error,diff);peak=std::max(peak,std::abs(double(v.ol[k])));hash=hashPCM(hash,v.ol[k]);hash=hashPCM(hash,v.orr[k]);}
  }
 }
 std::cout<<"CASE mode="<<(paced?(moderate?"paced-moderate":"paced-dense"):(profile?"profiled":"wall-only"))<<" rate="<<rate<<" filter="<<filters.front()<<" instances="<<filters.size()<<" blocks="<<count<<" budget_us="<<budget<<" mean_us="<<std::accumulate(wall.begin(),wall.end(),0.)/count<<" p95_us="<<quant(wall,.95)<<" p99_us="<<quant(wall,.99)<<" max_us="<<quant(wall,1)<<" callback_misses="<<misses<<" period_misses="<<periodMiss<<" max_late_us="<<worstLate<<" thread_total_us="<<double(cpu1-cpu0)/10<<" median_cycles="<<quant(cycle,.5)<<" p99_cycles="<<quant(cycle,.99)<<" max_cycles="<<quant(cycle,1)<<" peak="<<peak<<" max_error="<<error<<" hash="<<std::hex<<hash<<std::dec<<"\n";
 if(split){
  check(!paced&&profile&&instances.size()==4,"split mode contract");
  // Host path includes real queues, wrappers, and DSP. Replay identical
  // precomputed controls directly on freshly prepared states.
  alignas(zpAlignment) std::array<State,4> aligned{};
  for(unsigned j=0;j<4;++j){
   auto p=fixture(filters[j]);if(moderate){p.lfoDepth=.15f;p.envDepth=.1f;p.stepDepth=.1f;for(int i=0;i<8;++i)p.steps[i]=std::stof(std::to_string(float(i)/7));}
   check(d.a->prepare(aligned[j].data(),rate,&p)!=0,"split direct prepare");
  }
  std::vector<Sample> directTimes(count);std::vector<std::array<float,128>> directOut(size_t(count)*4);
  auto directCpuStart=thread100ns();
  for(unsigned b=0;b<count;++b){
   auto c0=cycles();auto t=Clock::now();
   for(unsigned j=0;j<4;++j){auto& dest=directOut[size_t(b)*4+j];
    for(unsigned i=0;i<64;++i){dest[2*i]=instances[j]->directInput[b][i];dest[2*i+1]=0.f;check(d.a->process(aligned[j].data(),&dest[2*i],&dest[2*i+1],1,&instances[j]->directControls[b][i])!=0,"split direct process");}
   }
   auto end=Clock::now();auto c1=cycles();directTimes[b]={us(end-t),0.,us(end-t),c1-c0};
  }
  auto directCpuEnd=thread100ns();
  std::vector<double> dw,dc;uint64_t directHash=14695981039346656037ULL;double maxDirectError=0.;unsigned directMiss=0;
  for(unsigned b=0;b<count;++b){auto a=directTimes[b];dw.push_back(a.wall);dc.push_back(double(a.cycles));directMiss+=a.wall>budget;
   csv<<(moderate?"split-direct-moderate":"split-direct-dense")<<','<<rate<<','<<filters.front()<<','<<filters.size()<<','<<b<<','<<budget<<','<<a.wall<<','<<a.cycles<<",0,"<<a.complete<<"\n";
   for(unsigned j=0;j<4;++j){auto& v=*instances[j]->blocks[b];auto& dest=directOut[size_t(b)*4+j];for(unsigned i=0;i<64;++i){check(std::isfinite(dest[2*i])&&dest[2*i+1]==0.f,"split direct finite/isolation");double err=std::abs(double(dest[2*i])-v.el[i]);check(err<=2e-7+1e-5*std::abs(v.el[i]),"split direct replay mismatch");maxDirectError=std::max(maxDirectError,err);directHash=hashPCM(directHash,dest[2*i]);directHash=hashPCM(directHash,dest[2*i+1]);}}
  }
  std::cout<<"SPLIT rate="<<rate<<" mode="<<(moderate?"moderate":"dense")<<" groups="<<count<<" host_median_cycles="<<quant(cycle,.5)<<" direct_median_cycles="<<quant(dc,.5)<<" host_p99_cycles="<<quant(cycle,.99)<<" direct_p99_cycles="<<quant(dc,.99)<<" host_thread_us="<<double(cpu1-cpu0)/10<<" direct_thread_us="<<double(directCpuEnd-directCpuStart)/10<<" direct_wall_misses="<<directMiss<<" direct_max_error="<<maxDirectError<<" host_hash="<<std::hex<<hash<<" direct_hash="<<directHash<<std::dec<<"\n";
 }
 return hash;
}
}
int wmain(int argc,wchar_t**argv){try{
 check(argc==3||argc==4,"TimingOracle bundle csv [smoke|split]");const std::string mode=argc==4?std::filesystem::path(argv[3]).string():"full";check(mode=="full"||mode=="smoke"||mode=="split","unknown mode");bool smoke=mode=="smoke";
 std::cout<<std::setprecision(10);
 DWORD_PTR processMask=0,systemMask=0;check(GetProcessAffinityMask(GetCurrentProcess(),&processMask,&systemMask)!=0&&processMask,"affinity");
 DWORD_PTR chosen=1;while(chosen<=processMask/2)chosen*=2;check((chosen&processMask)!=0,"affinity bit");
 auto previous=SetThreadAffinityMask(GetCurrentThread(),chosen);check(previous!=0,"pin thread");std::cout<<"AFFINITY mask="<<std::hex<<chosen<<std::dec<<" (same last allowed logical CPU; default priority, no CPU frequency assumption)\n";
 calibration();
 std::filesystem::path bundle=std::filesystem::absolute(argv[1]);Direct d(bundle/L"Contents/x86_64-win/ZPlaneEngine.dll");
 std::string err;auto module=Module::create(utf8(bundle),err);check(bool(module),"VST3 open");HostApplication host;auto fac=module->getFactory();fac.setHostContext(&host);
 std::ofstream csv{std::filesystem::path(argv[2])};check(bool(csv),"csv output");csv<<std::setprecision(10)<<"mode,rate,filter,instances,block,budget_us,wall_us,thread_cycles,start_late_us,complete_us\n";
 if(mode=="split"){
  for(double rate:{48000.,96000.})for(bool moderate:{true,false})measure(module,host,d,csv,rate,{2,17,22,55},true,false,moderate,512,true);
  csv.close();check(!csv.fail(),"csv close");SetThreadAffinityMask(GetCurrentThread(),previous);
  std::cout<<"PASS split timing data complete 4 matched host/direct configurations, 4096 group records (measurement only; not deadline qualification or ASIO)"<<std::endl;return 0;
 }
 unsigned cases=0;for(double rate:rates)for(unsigned f=1;f<=55;++f){if(smoke&&f!=2&&f!=22&&f!=55)continue;auto a=measure(module,host,d,csv,rate,{f},false,false,false,smoke?8:256);auto b=measure(module,host,d,csv,rate,{f},true,false,false,smoke?8:256);check(a==b,"profile instrumentation changed actual PCM");++cases;}
 for(double rate:{48000.,96000.})for(bool moderate:{true,false})measure(module,host,d,csv,rate,{2,17,22,55},true,true,moderate,smoke?16:512);
 csv.close();check(!csv.fail(),"csv close");SetThreadAffinityMask(GetCurrentThread(),previous);
 std::cout<<"PASS timing data complete matched cases="<<cases<<" unpaced callbacks="<<cases*2*(smoke?8:256)<<" paced groups="<<4*(smoke?16:512)<<" (measurement completion only; not deadline qualification or ASIO)\n";return 0;
 }catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}}
