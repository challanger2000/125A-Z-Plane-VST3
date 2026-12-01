// Native exported VST3 lifecycle; separate supervised child, no JUCE linkage.
// Actual HWND attachment and message pump. No Studio Pro claim.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/gui/iplugview.h"
#include <windows.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
using namespace Steinberg; using namespace Steinberg::Vst; using namespace VST3::Hosting;
namespace {
void require(bool v,const char* s){if(!v)throw std::runtime_error(s);}
void pump(DWORD ms){
 const auto end=GetTickCount64()+ms;
 do{MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){
  require(m.message!=WM_QUIT,"unexpected WM_QUIT");TranslateMessage(&m);DispatchMessageW(&m);
 }Sleep(1);}while(GetTickCount64()<end);
}
struct Frame final:IPlugFrame{
 uint32 refs=1;
 tresult PLUGIN_API queryInterface(const TUID id,void** out) override {
  if(!out)return kInvalidArgument;*out=nullptr;
  if(FUnknownPrivate::iidEqual(id,IPlugFrame::iid)||FUnknownPrivate::iidEqual(id,FUnknown::iid)){*out=static_cast<IPlugFrame*>(this);addRef();return kResultOk;}
  return kNoInterface;
 }
 uint32 PLUGIN_API addRef() override {return ++refs;}
 uint32 PLUGIN_API release() override {return --refs;}
 tresult PLUGIN_API resizeView(IPlugView* view,ViewRect* size) override {return view&&size?view->onSize(size):kInvalidArgument;}
};
BOOL CALLBACK countChild(HWND,LPARAM p){++*reinterpret_cast<unsigned*>(p);return TRUE;}
unsigned children(HWND w){unsigned count=0;EnumChildWindows(w,countChild,reinterpret_cast<LPARAM>(&count));return count;}
struct Window{
 HWND h=CreateWindowExW(0,L"STATIC",L"125A lifecycle test",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,1100,900,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
 Window(){require(h!=nullptr,"host HWND");}
 ~Window(){if(h)DestroyWindow(h);}
};
void exercise(const std::string& path,bool pin,const std::filesystem::path& dll,unsigned round){
 require(!GetModuleHandleW(L"125A Z-Plane.vst3")&&!GetModuleHandleW(L"ZPlaneEngine.dll"),"modules already loaded before round");
 HostApplication host;
 HMODULE retained=nullptr;
 {
  std::string error;auto module=Module::create(path,error);require(bool(module),"VST3 module load");
  {
   auto factory=module->getFactory();factory.setHostContext(&host);
   bool found=false;
   for(auto info:factory.classInfos())if(info.category()==kVstAudioEffectClass){
    auto comp=factory.createInstance<IComponent>(info.ID());require(bool(comp)&&comp->initialize(&host)==kResultOk,"component init");
    TUID ctrlId{};require(comp->getControllerClassId(ctrlId)==kResultOk,"controller class ID");
    auto ctrl=factory.createInstance<IEditController>(VST3::UID::fromTUID(ctrlId));require(bool(ctrl)&&ctrl->initialize(&host)==kResultOk,"controller init");
    IConnectionPoint *a=nullptr,*b=nullptr;
    require(comp->queryInterface(IConnectionPoint::iid,reinterpret_cast<void**>(&a))==kResultOk&&a,"component connection");
    require(ctrl->queryInterface(IConnectionPoint::iid,reinterpret_cast<void**>(&b))==kResultOk&&b,"controller connection");
    require(a->connect(b)==kResultOk&&b->connect(a)==kResultOk,"connect");
    IAudioProcessor* proc=nullptr;
    require(comp->queryInterface(IAudioProcessor::iid,reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor");
    require(comp->activateBus(kAudio,kInput,0,true)==kResultOk&&comp->activateBus(kAudio,kOutput,0,true)==kResultOk,"bus");
    ProcessSetup setup{};setup.processMode=kRealtime;setup.symbolicSampleSize=kSample32;setup.sampleRate=48000;setup.maxSamplesPerBlock=64;
    require(proc->setupProcessing(setup)==kResultOk&&comp->setActive(true)==kResultOk&&proc->setProcessing(true)==kResultOk,"start");
    require(GetModuleHandleW(L"125A Z-Plane.vst3")&&GetModuleHandleW(L"ZPlaneEngine.dll"),"both modules must be loaded");
    if(pin){retained=LoadLibraryW(dll.c_str());require(retained!=nullptr,"pin negative fixture");}
    for(unsigned n=0;n<3;++n){
     Window window;Frame frame;
     auto* view=ctrl->createView(ViewType::kEditor);require(view,"editor create");
     require(view->setFrame(&frame)==kResultOk,"frame");
     require(view->isPlatformTypeSupported(kPlatformTypeHWND)==kResultTrue&&view->attached(window.h,kPlatformTypeHWND)==kResultOk,"HWND attached");
     require(children(window.h)>0,"no attached child HWND");
     RedrawWindow(window.h,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);pump(180);
     ViewRect size{};require(view->getSize(&size)==kResultOk&&size.getWidth()>0&&size.getHeight()>0,"editor size");
     size.right=size.left+1000;size.bottom=size.top+820;
     require(view->checkSizeConstraint(&size)==kResultOk&&view->onSize(&size)==kResultOk,"editor resize");pump(180);
     require(view->removed()==kResultOk,"editor removed");
     require(view->setFrame(nullptr)==kResultOk,"frame clear");view->release();pump(100);
     require(frame.refs==1,"frame reference leak");require(children(window.h)==0,"child HWND remains after removal");
     std::cout<<"VIEW round="<<round<<" cycle="<<n<<" removed"<<std::endl;
    }
    require(proc->setProcessing(false)==kResultOk&&comp->setActive(false)==kResultOk,"stop");
    proc->release();
    require(b->disconnect(a)==kResultOk&&a->disconnect(b)==kResultOk,"disconnect");
    a->release();b->release();
    require(ctrl->terminate()==kResultOk&&comp->terminate()==kResultOk,"terminate");found=true;break;
   }
   require(found,"audio class");
  } // factory and all interfaces released before module destructor
 } // SDK ExitDll + FreeLibrary
 pump(100);
 const bool vst=GetModuleHandleW(L"125A Z-Plane.vst3")!=nullptr;
 const bool engine=GetModuleHandleW(L"ZPlaneEngine.dll")!=nullptr;
 std::cout<<"UNLOAD round="<<round<<" vst="<<vst<<" engine="<<engine<<std::endl;
 if(retained)FreeLibrary(retained); // preserve the detection result before cleanup
 require(!vst&&!engine,"module remains loaded");
}
}
int main(int argc,char** argv){
 try{
  require(argc==3,"EditorUnloadOracle bundle normal|retain-engine");
  std::string mode=argv[2];require(mode=="normal"||mode=="retain-engine","mode");
  auto dll=std::filesystem::u8path(argv[1])/L"Contents"/L"x86_64-win"/L"ZPlaneEngine.dll";
  for(unsigned i=0;i<3;++i)exercise(argv[1],mode=="retain-engine",dll,i);
  std::cout<<"PASS 3 module unloads, 9 attached editor lifecycles"<<std::endl;
  return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<std::endl;return 1;}
}
