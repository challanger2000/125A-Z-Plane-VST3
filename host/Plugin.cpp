#include "EngineABI.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <windows.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <algorithm>
#include <vector>

namespace {
void moduleAnchor() {}
class Backend {
    HMODULE handle{};
public:
    const ZPApi* api{};
    Backend() {
        HMODULE self{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&moduleAnchor), &self)) return;
        std::vector<wchar_t> path(32768);
        const auto n=GetModuleFileNameW(self,path.data(),static_cast<DWORD>(path.size()));
        if(n==0||n>=path.size())return;
        auto file=juce::File(juce::String(path.data())).getSiblingFile("ZPlaneEngine.dll");
        handle=LoadLibraryExW(file.getFullPathName().toWideCharPointer(),nullptr,
                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!handle)return;
        const auto get=reinterpret_cast<ZPGetApi>(GetProcAddress(handle,"zp_get_api"));
        if(!get)return;
        const auto* candidate=get();
        if(candidate && candidate->version==zpVersion && candidate->size==sizeof(ZPApi)
            && candidate->stateBytes>0 && candidate->stateBytes<=zpStateCapacity
            && candidate->alignment>0 && zpAlignment%candidate->alignment==0
            && candidate->name && candidate->prepare && candidate->process && candidate->response) api=candidate;
    }
    ~Backend(){if(handle)FreeLibrary(handle);}
    Backend(const Backend&)=delete;Backend& operator=(const Backend&)=delete;
};
struct Spec {juce::String id,label;float low,high,initial,interval;};
std::vector<Spec> specs(){
    std::vector<Spec> v={{"morph","Morph",0,1,.5f,0},{"res","Resonance",0,1,.5f,0},
      {"mix","Mix",0,1,1,0},{"lfo_rate","LFO Rate Hz",.01f,20,.5f,0},{"lfo_depth","LFO Depth",0,1,0,0},
      {"env_depth","Envelope Depth",0,1,0,0},{"step_rate","Step Rate Hz",.1f,40,2,0},{"step_depth","Step Depth",0,1,0,0}};
    for(int i=0;i<8;++i)v.push_back({"step"+juce::String(i),"Step "+juce::String(i+1),0,1,0,0});
    const int defaults[]={32,96,64,32,96,64};
    for(int i=0;i<6;++i)v.push_back({"dyn"+juce::String(i),"Programmable "+juce::String(i+1),0,127,float(defaults[i]),1});
    for(int i=0;i<6;++i)for(int j=0;j<5;++j){
        const auto suffix=juce::String(i)+"_"+juce::String(j);
        const char* labels[]={"Type","A Frequency","A Resonance","B Frequency","B Resonance"};
        const int defaultsFirst[]={3,32,64,96,64};
        v.push_back({"designer"+suffix,"Section "+juce::String(i+1)+" "+labels[j],0,j==0?3.f:127.f,i==0?float(defaultsFirst[j]):0.f,1});
    }
    return v;
}
class Processor final:public juce::AudioProcessor {
    Backend backend;
    std::vector<Spec> definitions=specs();
    juce::AudioProcessorValueTreeState::ParameterLayout layout(){
        juce::AudioProcessorValueTreeState::ParameterLayout out;
        juce::StringArray names;
        names.add("No Filter");
        for(unsigned i=1;i<=55;++i){const char* n=backend.api?backend.api->name(i):nullptr;names.add(n?juce::String::fromUTF8(n):("Filter "+juce::String(i)));}
        out.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"filter",1},"Filter",names,0));
        out.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"bypass",1},"Bypass",false));
        for(auto& d:definitions)out.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{d.id,1},d.label,juce::NormalisableRange<float>(d.low,d.high,d.interval),d.initial));
        return out;
    }
    juce::AudioProcessorValueTreeState params;
    std::vector<std::atomic<float>*> cached;
    std::atomic<float>* selected{},*bypass{};
    alignas(zpAlignment) std::array<std::byte,zpStateCapacity> engine{};
    std::atomic<int> statusCode{0};
    std::atomic<double> displayRate{0};
    bool ready=false;
public:
    Processor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),
       params(*this,nullptr,"ZPlaneState",layout()){
        selected=params.getRawParameterValue("filter");bypass=params.getRawParameterValue("bypass");
        for(auto& d:definitions)cached.push_back(params.getRawParameterValue(d.id));
        statusCode.store(backend.api?1:-1);
    }
    const juce::String getName() const override{return "125A Z-Plane";}
    bool acceptsMidi() const override{return false;}
    bool producesMidi() const override{return false;}
    bool isMidiEffect() const override{return false;}
    double getTailLengthSeconds() const override{return 5.;} // provisional; verify actual longest tail
    int getNumPrograms() override{return 1;}
    int getCurrentProgram() override{return 0;}
    void setCurrentProgram(int) override{}
    const juce::String getProgramName(int) override{return "Default";}
    void changeProgramName(int,const juce::String&) override{}
    bool isBusesLayoutSupported(const BusesLayout& b)const override{
        return b.getMainInputChannelSet()==juce::AudioChannelSet::stereo()&&b.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
    }
    ZPControls controls(bool forceBypass=false)const noexcept{
        ZPControls p{};
        auto sane=[](float x,float fallback,float lo,float hi){return std::isfinite(x)?std::clamp(x,lo,hi):fallback;};
        p.filter=unsigned(sane(selected->load(),0,0,55));
        auto get=[&](size_t k){const auto& d=definitions[k];return sane(cached[k]->load(),d.initial,d.low,d.high);};
        p.morph=get(0);p.resonance=get(1);p.mix=(forceBypass||bypass->load()>=.5f)?0.f:get(2);
        p.lfoRate=get(3);p.lfoDepth=get(4);p.envDepth=get(5);p.stepRate=get(6);p.stepDepth=get(7);
        for(unsigned i=0;i<8;++i)p.steps[i]=get(8+i);
        for(unsigned i=0;i<6;++i)p.dynamic[i]=int(get(16+i));
        for(unsigned i=0;i<6;++i)for(unsigned j=0;j<5;++j)p.designer[i][j]=int(get(22+i*5+j));
        return p;
    }
    void prepareToPlay(double rate,int)override{
        ready=false;displayRate.store(rate);
        if(!backend.api){statusCode.store(-1);return;}
        auto p=controls();ready=backend.api->prepare(engine.data(),rate,&p)!=0;
        statusCode.store(ready?2:-2);
    }
    void releaseResources()override{ready=false;}
    void run(juce::AudioBuffer<float>& b,bool forced)noexcept{
        juce::ScopedNoDenormals noDenormals;
        if(!ready||b.getNumChannels()!=2||b.getNumSamples()==0)return;
        auto p=controls(forced);
        if(!backend.api->process(engine.data(),b.getWritePointer(0),b.getWritePointer(1),unsigned(b.getNumSamples()),&p))statusCode.store(-3);
    }
    void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m)override{m.clear();run(b,false);}
    void processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer& m)override{m.clear();run(b,true);}
    juce::AudioProcessorParameter* getBypassParameter()const override{return params.getParameter("bypass");}
    bool hasEditor()const override{return true;}
    juce::AudioProcessorEditor* createEditor()override;
    void getStateInformation(juce::MemoryBlock& b)override{if(auto xml=params.copyState().createXml())copyXmlToBinary(*xml,b);}
    void setStateInformation(const void* data,int bytes)override{
        if(bytes<=0||bytes>1024*1024)return;
        if(auto xml=getXmlFromBinary(data,bytes)){auto state=juce::ValueTree::fromXml(*xml);if(state.hasType(params.state.getType()))params.replaceState(state);}
    }
    int status()const noexcept{return statusCode.load();}
    double rate()const noexcept{return displayRate.load();}
    double response(const ZPControls& p,double hz,double sr)const noexcept{return backend.api?backend.api->response(&p,hz,sr):-1.;}
};
class Editor final:public juce::AudioProcessorEditor,private juce::Timer {
    Processor& proc;
    juce::GenericAudioProcessorEditor controls;
    juce::Viewport viewport;
public:
    Editor(Processor& p):AudioProcessorEditor(p),proc(p),controls(p){
        addAndMakeVisible(viewport);viewport.setViewedComponent(&controls,false);viewport.setScrollBarsShown(true,false);
        setResizable(true,true);setResizeLimits(540,480,1200,1000);setSize(800,720);startTimerHz(15);
    }
    ~Editor()override{stopTimer();viewport.setViewedComponent(nullptr,false);}
    void resized()override{viewport.setBounds(getLocalBounds().withTrimmedTop(220));controls.setSize(juce::jmax(500,viewport.getWidth()-18),controls.getHeight());}
    void timerCallback()override{repaint(0,0,getWidth(),220);}
    void paint(juce::Graphics& g)override{
        g.fillAll(juce::Colour(0xff171b21));
        g.setColour(juce::Colours::white);g.setFont(22.f);g.drawText("125A Z-Plane",16,10,getWidth()-32,30,juce::Justification::centredLeft);
        const int s=proc.status();const auto label=s==-1?"Private DSP module missing":s==-2?"Unsupported sample rate / initialization failed":s==-3?"DSP input or processing fault":s==2?"DSP active":"DSP not prepared";
        g.setColour(s<0?juce::Colours::orange:juce::Colours::lightgrey);g.setFont(13.f);g.drawText(label,16,42,getWidth()-32,20,juce::Justification::centredLeft);
        juce::Rectangle<float> area(16,68,float(getWidth()-32),140);
        g.setColour(juce::Colour(0xff0c1016));g.fillRoundedRectangle(area,4.f);
        if(s<0||proc.rate()<=0)return;
        auto p=proc.controls();const double sr=proc.rate();const double maxHz=std::min(20000.,sr*.49);if(maxHz<=20.)return;
        juce::Path path;bool started=false;
        for(int i=0;i<=200;++i){
            const double hz=20.*std::pow(maxHz/20.,double(i)/200.);
            const double amp=proc.response(p,hz,sr);
            if(!std::isfinite(amp)||amp<0){started=false;continue;}
            const double db=std::clamp(20.*std::log10(std::max(amp,1e-8)),-48.,24.);
            const float x=area.getX()+area.getWidth()*float(i)/200.f,y=area.getBottom()-area.getHeight()*float((db+48.)/72.);
            if(started)path.lineTo(x,y);else{path.startNewSubPath(x,y);started=true;}
        }
        g.setColour(juce::Colour(0xff54c7ce));g.strokePath(path,juce::PathStrokeType(2.f));
        g.setColour(juce::Colours::lightgrey);g.setFont(11.f);g.drawText("STATIC FILTER RESPONSE · 20 Hz – 20 kHz",area.toNearestInt().reduced(8),juce::Justification::bottomLeft);
    }
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}
