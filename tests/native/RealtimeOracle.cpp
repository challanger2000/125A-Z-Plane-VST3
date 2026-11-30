// Diagnostic for the actual P008 host with synthetic DSP only.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include <windows.h>
#include <intrin.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace VST3::Hosting;
namespace {
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
struct Site {uintptr_t rva{};uint64_t calls{},contended{};};
struct Trace {std::array<Site,128> sites{};unsigned used{};uint64_t calls{},contended{},overflow{},tries{},tryFailures{};};
thread_local Trace* activeTrace=nullptr;
using EnterFn=void (WINAPI*)(LPCRITICAL_SECTION);
EnterFn original=nullptr;
using TryFn=BOOL (WINAPI*)(LPCRITICAL_SECTION);
TryFn originalTry=nullptr;
thread_local LPCRITICAL_SECTION captured=nullptr;
uintptr_t imageBase=0;
__declspec(noinline) void WINAPI tracedEnter(LPCRITICAL_SECTION cs){
 auto* t=activeTrace;
 if(!t){original(cs);return;}
 if(!captured)captured=cs;
 const auto site=reinterpret_cast<uintptr_t>(_ReturnAddress())-imageBase;
 const bool contended=TryEnterCriticalSection(cs)==0;
 if(contended)original(cs);
 ++t->calls;if(contended)++t->contended;
 unsigned i=0;for(;i<t->used;++i)if(t->sites[i].rva==site)break;
 if(i==t->used){if(i==t->sites.size()){++t->overflow;return;}t->sites[i].rva=site;++t->used;}
 ++t->sites[i].calls;if(contended)++t->sites[i].contended;
}
__declspec(noinline) BOOL WINAPI tracedTry(LPCRITICAL_SECTION cs){
 auto* t=activeTrace;
 const auto result=originalTry(cs);
 if(t){if(!captured)captured=cs;++t->tries;if(!result)++t->tryFailures;}
 return result;
}
struct ImportHook {
 ULONG_PTR* slot{};ULONG_PTR saved{};
 ULONG_PTR* trySlot{};ULONG_PTR trySaved{};
 explicit ImportHook(HMODULE mod){
  require(mod!=nullptr,"loaded module handle");auto* b=reinterpret_cast<unsigned char*>(mod);imageBase=reinterpret_cast<uintptr_t>(b);
  auto* dos=reinterpret_cast<IMAGE_DOS_HEADER*>(b);require(dos->e_magic==IMAGE_DOS_SIGNATURE,"DOS");
  auto* nt=reinterpret_cast<IMAGE_NT_HEADERS64*>(b+dos->e_lfanew);require(nt->Signature==IMAGE_NT_SIGNATURE&&nt->FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64,"PE");
  auto* desc=reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(b+nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
  for(;desc->Name;++desc){if(!desc->OriginalFirstThunk)continue;
   auto* names=reinterpret_cast<IMAGE_THUNK_DATA64*>(b+desc->OriginalFirstThunk);auto* iat=reinterpret_cast<IMAGE_THUNK_DATA64*>(b+desc->FirstThunk);
   for(;names->u1.AddressOfData;++names,++iat){if(IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal))continue;
    auto* n=reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(b+names->u1.AddressOfData);
    if(std::strcmp(reinterpret_cast<char*>(n->Name),"EnterCriticalSection")==0){require(!slot,"multiple slots");slot=reinterpret_cast<ULONG_PTR*>(&iat->u1.Function);}
    if(std::strcmp(reinterpret_cast<char*>(n->Name),"TryEnterCriticalSection")==0){require(!trySlot,"multiple try slots");trySlot=reinterpret_cast<ULONG_PTR*>(&iat->u1.Function);}
   }
  }
  require(slot||trySlot,"critical-section imports missing");
  if(slot){saved=*slot;original=reinterpret_cast<EnterFn>(saved);put(slot,reinterpret_cast<ULONG_PTR>(&tracedEnter));}
  if(trySlot){trySaved=*trySlot;originalTry=reinterpret_cast<TryFn>(trySaved);put(trySlot,reinterpret_cast<ULONG_PTR>(&tracedTry));}
 }
 static void put(ULONG_PTR* p,ULONG_PTR value){DWORD old=0,tmp=0;require(VirtualProtect(p,sizeof(*p),PAGE_READWRITE,&old)!=0,"IAT write");*p=value;require(VirtualProtect(p,sizeof(*p),old,&tmp)!=0,"IAT restore protection");}
 ~ImportHook(){if(slot){DWORD old=0,tmp=0;if(VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&old)){*slot=saved;VirtualProtect(slot,sizeof(*slot),old,&tmp);}}
 if(trySlot){DWORD old=0,tmp=0;if(VirtualProtect(trySlot,sizeof(*trySlot),PAGE_READWRITE,&old)){*trySlot=trySaved;VirtualProtect(trySlot,sizeof(*trySlot),old,&tmp);}}}
};
constexpr ParamID filter=872991608u,morph=104083720u,mix=108124u;
double readValue(const std::string& xml,const char* id){
 auto p=xml.find(std::string("id=\"")+id+"\"");require(p!=std::string::npos,"missing parameter");
 auto begin=xml.rfind("<PARAM",p),end=xml.find("/>",p);require(begin!=std::string::npos&&end!=std::string::npos,"PARAM tag");
 auto v=xml.find("value=\"",begin);require(v!=std::string::npos&&v<end,"value");v+=7;
 auto z=xml.find('"',v);require(z<end,"value end");return std::stod(xml.substr(v,z-v));
}
std::pair<double,double> savePair(IComponent& c){
 MemoryStream s;require(c.getState(&s)==kResultOk&&s.getSize()>9,"state save");
 uint32 magic=0,n=0;std::memcpy(&magic,s.getData(),4);std::memcpy(&n,s.getData()+4,4);
 require(magic==0x21324356u&&n<static_cast<uint64_t>(s.getSize())-8,"state header");
 std::string x(s.getData()+8,n);return {readValue(x,"morph"),readValue(x,"mix")};
}
void add(ParameterChanges& changes,ParamID id,int offset,double value){
 int32 index=0,point=0;auto* q=changes.addParameterData(id,index);require(q&&q->addPoint(offset,value,point)==kResultOk,"queue");
}
void printTrace(const char* label,const Trace& t){
 std::cout<<label<<" lock attempts="<<t.calls<<" contended="<<t.contended<<" sites="<<t.used<<" overflow="<<t.overflow<<" try="<<t.tries<<" try_failed="<<t.tryFailures<<"\n";
 for(unsigned i=0;i<t.used;++i)std::cout<<"  return_RVA=0x"<<std::hex<<t.sites[i].rva<<std::dec<<" calls="<<t.sites[i].calls<<" contended="<<t.sites[i].contended<<"\n";
}
void run(const std::string& path,const std::string& mode){
 const bool expectTorn=mode=="old";
 std::string error;auto module=Module::create(path,error);require(bool(module),"module open");
 HostApplication host;auto factory=module->getFactory();factory.setHostContext(&host);
 for(const auto& info:factory.classInfos()){
  if(info.category()!=kVstAudioEffectClass)continue;
  auto c=factory.createInstance<IComponent>(info.ID());require(bool(c)&&c->initialize(&host)==kResultOk,"initialize");
  IAudioProcessor* proc=nullptr;require(c->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
  require(c->activateBus(kAudio,kInput,0,true)==kResultOk&&c->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
  ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=48000.;setup.maxSamplesPerBlock=64;
  require(proc->setupProcessing(setup)==kResultOk&&c->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"setup");
  ImportHook hook(GetModuleHandleW(L"125A Z-Plane.vst3"));
  ParameterChanges initial(3);add(initial,filter,0,1./55.);add(initial,morph,0,0.);add(initial,mix,0,0.);
  ProcessContext ctx{};ctx.sampleRate=48000.;ctx.state=ProcessContext::kPlaying;
  ProcessData flush{};flush.processMode=kRealtime;flush.symbolicSampleSize=kSample32;flush.inputParameterChanges=&initial;flush.processContext=&ctx;
  require(proc->process(flush)==kResultOk,"initial flush");
  auto pair=savePair(*c);require(pair.first==0.&&pair.second==0.,"initial paired state");
  constexpr unsigned frames=64;
  auto processBlock=[&](ParameterChanges* changes,int expected=-1){
   std::array<float,frames> l{},r{},ol{},orr{};l.fill(.5f);r.fill(-.25f);
   Sample32* in[]{l.data(),r.data()},*out[]{ol.data(),orr.data()};
   AudioBusBuffers input{},output{};input.numChannels=output.numChannels=2;input.channelBuffers32=in;output.channelBuffers32=out;
   ProcessData d{};d.processMode=kRealtime;d.symbolicSampleSize=kSample32;d.numSamples=frames;d.numInputs=d.numOutputs=1;d.inputs=&input;d.outputs=&output;d.inputParameterChanges=changes;d.processContext=&ctx;
   const auto result=proc->process(d);
   if(expected==2?result==kResultOk:result!=kResultOk)return false;
   for(unsigned k=0;k<frames;++k){
    if(!std::isfinite(ol[k])||!std::isfinite(orr[k]))return false;
    if(expected==0&&(ol[k]!=.5f||orr[k]!=-.25f))return false;
    if((expected==1||expected==2)&&(ol[k]!=0.f||orr[k]!=0.f))return false;
   }
   return true;
  };
  Trace quiet{};captured=nullptr;activeTrace=&quiet;bool ok=true;for(int i=0;i<1000;++i)if(!processBlock(nullptr,0)){ok=false;break;}activeTrace=nullptr;
  require(ok&&(quiet.calls+quiet.tries)>0&&quiet.overflow==0&&captured,"quiet trace");printTrace("No automation, 1000 callbacks",quiet);
  // FL host-name counterprobe: use an executable named FL64.exe to exercise
  // JUCE's actual Windows host-detection path. Capture the first actual lock.
  if(mode=="fl-old"||mode=="fl-new"){
   const bool old=mode=="fl-old";
   require(old?(quiet.calls==1000&&quiet.tries==1000):(quiet.calls==0&&quiet.tries==2000),"FL detection / two-lock path not exercised");
   auto* lock=captured;
   HANDLE release=CreateEventW(nullptr,TRUE,FALSE,nullptr);require(release!=nullptr,"release event");
   std::atomic<bool> held{false},released{false};
   std::thread holder([&]{EnterCriticalSection(lock);held.store(true,std::memory_order_release);WaitForSingleObject(release,500);released.store(true,std::memory_order_release);LeaveCriticalSection(lock);});
   while(!held.load(std::memory_order_acquire))std::this_thread::yield();
   ParameterChanges change(1);add(change,morph,63,.5);
   Trace contention{};activeTrace=&contention;
   const bool rendered=processBlock(&change,old?0:2);
   activeTrace=nullptr;const bool returnedWhileHeld=!released.load(std::memory_order_acquire);
   SetEvent(release);holder.join();CloseHandle(release);
   require(rendered,"FL contended PCM or status");
   if(old)require(!returnedWhileHeld&&contention.contended==1&&savePair(*c).first==.5,"old FL blocking path not reproduced");
   else {
    require(returnedWhileHeld&&contention.calls==0&&contention.tryFailures==1&&savePair(*c).first==0,"FL rejection mutated state or waited");
    require(processBlock(&change,0)&&savePair(*c).first==.5,"FL valid retry");
   }
   printTrace("Forced real FL lifecycle contention",contention);
   std::cout<<(old?"PASS P013 FL blocking negative":"PASS P016 FL immediate failure, silence, state unchanged, valid retry")<<"\n";
   require(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"deactivate");
   proc->release();require(c->terminate()==kResultOk,"terminate");return;
  }
  // Capture the actual lifecycle critical section from the quiet callback.
  // An independent thread owns that exact OS object until explicitly released
  // or a bounded wait expires. No injected fake TryEnter result.
  if(mode=="new"||mode=="previous"){
   auto* lock=captured;
   HANDLE release=CreateEventW(nullptr,TRUE,FALSE,nullptr);require(release!=nullptr,"release event");
   std::atomic<bool> held{false},released{false};
   std::thread holder([&]{EnterCriticalSection(lock);held.store(true,std::memory_order_release);WaitForSingleObject(release,500);released.store(true,std::memory_order_release);LeaveCriticalSection(lock);});
   while(!held.load(std::memory_order_acquire))std::this_thread::yield();
   Trace contention{};activeTrace=&contention;
   const bool rendered=processBlock(nullptr,mode=="new"?1:0);
   activeTrace=nullptr;const bool returnedWhileHeld=!released.load(std::memory_order_acquire);
   SetEvent(release);holder.join();CloseHandle(release);
   require(rendered,"contended output differs from declared contract");
   if(mode=="new")require(returnedWhileHeld&&contention.calls==0&&contention.tryFailures==1,"new callback waited or failed nonblocking proof");
   else require(!returnedWhileHeld&&contention.contended==1,"old blocking path not reproduced");
   require(processBlock(nullptr,0),"normal audio failed to resume after lifecycle contention");
   printTrace("Forced real lifecycle contention",contention);
   std::cout<<(mode=="new"?"PASS callback returned while lock held, silence and normal recovery":"PASS old callback waited for held lock")<<"\n";
  }
  ParameterChanges up(2),down(2);for(auto id:{morph,mix}){add(up,id,63,1.);add(down,id,63,0.);}
  Trace dense{};std::atomic<bool> go{false},done{false},err{false};std::atomic<unsigned> blocks{0};
  std::thread audio([&]{
   while(!go.load(std::memory_order_acquire))std::this_thread::yield();
   activeTrace=&dense;
   for(unsigned i=0;i<6000;++i){if(!processBlock(i%2?&down:&up)){err=true;break;}blocks.fetch_add(1,std::memory_order_relaxed);}
   activeTrace=nullptr;done.store(true,std::memory_order_release);
  });
  unsigned saves=0,torn=0;double firstA=0,firstB=0;
  go.store(true,std::memory_order_release);
  try{
   while(!done.load(std::memory_order_acquire)){
    auto p=savePair(*c);++saves;
    if(p.first!=p.second){if(torn==0){firstA=p.first;firstB=p.second;}++torn;}
   }
  }catch(...){audio.join();throw;}
  audio.join();
  require(!err&&blocks==6000&&saves>=100&&dense.overflow==0,"concurrent diagnostic incomplete");
  printTrace("Dense paired automation plus concurrent saves, 6000 callbacks",dense);
  std::cout<<"Concurrent saves="<<saves<<" torn="<<torn<<" first_morph="<<firstA<<" first_mix="<<firstB<<"\n";
  auto final=savePair(*c);require(final.first==0&&final.second==0,"final pair");
  require(expectTorn ? torn>0 : torn==0,expectTorn?"negative control failed to expose torn state":"coherent save regression failed");
  if(mode=="new"){require(quiet.calls==0&&dense.calls==0&&quiet.tries==1000&&dense.tries==6000,"blocking callback acquisition or missing lifecycle try");std::cout<<"PASS zero blocking critical-section calls\n";}
  else if(mode=="previous"){require(quiet.calls==1000&&dense.calls==6000,"P012 baseline mismatch");}
  else if(mode=="baseline"){require(dense.calls>6000,"old notification overhead not reproduced");std::cout<<"PASS old per-sample lock negative control\n";}
  std::cout<<(expectTorn?"PASS old torn-state negative control":"PASS all concurrent saves coherent")<<"\n";
  require(proc->setProcessing(false)==kResultOk&&c->setActive(false)==kResultOk,"deactivate");
  proc->release();require(c->terminate()==kResultOk,"terminate");return;
 }
 throw std::runtime_error("audio class absent");
}
}
int main(int argc,char** argv){try{require(argc==3,"RealtimeOracle plugin.vst3 old|new");require(std::string(argv[2])=="old"||std::string(argv[2])=="new"||std::string(argv[2])=="baseline"||std::string(argv[2])=="previous"||std::string(argv[2])=="fl-old"||std::string(argv[2])=="fl-new","mode");run(argv[1],argv[2]);return 0;}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
