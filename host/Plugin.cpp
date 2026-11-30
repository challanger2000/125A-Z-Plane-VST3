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
#include <charconv>
#include <limits>
#include <mutex>
#include <chrono>
#include <thread>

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
    std::vector<juce::RangedAudioParameter*> cached;
    juce::RangedAudioParameter* selected{},*bypass{};
    static float plain(const juce::RangedAudioParameter* p)noexcept{return p->convertFrom0to1(p->getValue());}
    alignas(zpAlignment) std::array<std::byte,zpStateCapacity> engine{};
    std::atomic<int> statusCode{0};
    std::atomic<double> displayRate{0};
    bool ready=false, renderOK=true, recoveryRequired=false;
    std::mutex restoreMutex;
    std::atomic<uint64_t> restoreEpoch{0};
    // Recall and one audio automation group are mutually exclusive writers.
    std::atomic_flag parameterWriter=ATOMIC_FLAG_INIT;
    // Single VST3 processing writer. Odd while one sample's complete queue group is applied.
    std::atomic<uint64_t> automationEpoch{0};
    ZPControls lastAudioControls{};
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
public:
    Processor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true)),
       params(*this,nullptr,"ZPlaneState",layout()){
        selected=params.getParameter("filter");bypass=params.getParameter("bypass");
        for(auto& d:definitions)cached.push_back(params.getParameter(d.id));
        lastAudioControls=controls();
        statusCode.store(backend.api?1:-1);
    }
    const juce::String getName() const override{return "125A Z-Plane";}
    bool acceptsMidi() const override{return false;}
    bool producesMidi() const override{return false;}
    bool isMidiEffect() const override{return false;}
    double getTailLengthSeconds() const override{return std::numeric_limits<double>::infinity();} // IIR has no proven finite worst-case cutoff
    int getNumPrograms() override{return 1;}
    int getCurrentProgram() override{return 0;}
    void setCurrentProgram(int) override{}
    const juce::String getProgramName(int) override{return "Default";}
    void changeProgramName(int,const juce::String&) override{}
    bool isBusesLayoutSupported(const BusesLayout& b)const override{
        return b.getMainInputChannelSet()==juce::AudioChannelSet::stereo()&&b.getMainOutputChannelSet()==juce::AudioChannelSet::stereo();
    }
    ZPControls controls(bool forceBypass=false,bool forAudio=false)const noexcept{
        ZPControls p{};
        auto sane=[](float x,float fallback,float lo,float hi){return std::isfinite(x)?std::clamp(x,lo,hi):fallback;};
        p.filter=unsigned(sane(plain(selected),0,0,55));
        auto get=[&](size_t k){const auto& d=definitions[k];return sane(plain(cached[k]),d.initial,d.low,d.high);};
        p.morph=get(0);p.resonance=get(1);p.mix=(forceBypass||plain(bypass)>=.5f)?0.f:get(2);
        p.lfoRate=get(3);p.lfoDepth=get(4);p.envDepth=get(5);p.stepRate=get(6);p.stepDepth=get(7);
        for(unsigned i=0;i<8;++i)p.steps[i]=get(8+i);
        // Inactive generator fields cannot affect the current target. State and
        // GUI still capture every field; selecting a generator reads its latest
        // accepted values immediately (including automation while inactive).
        if(!forAudio||(p.filter>=18&&p.filter<=21))
            for(unsigned i=0;i<6;++i)p.dynamic[i]=int(get(16+i));
        if(!forAudio||p.filter==22)
            for(unsigned i=0;i<6;++i)for(unsigned j=0;j<5;++j)p.designer[i][j]=int(get(22+i*5+j));
        return p;
    }
    void prepareToPlay(double rate,int)override{
        ready=false;recoveryRequired=false;renderOK=true;displayRate.store(rate);
        if(!backend.api){statusCode.store(-1);return;}
        auto p=audioControls();ready=backend.api->prepare(engine.data(),rate,&p)!=0;
        statusCode.store(ready?2:-2);
    }
    void releaseResources()override{ready=false;recoveryRequired=false;}
    bool isPrepared()const noexcept{return ready;}
    bool lastRenderSucceeded()const noexcept{return renderOK;}
    ZPControls audioControls(bool forced=false)noexcept{
        const auto before=restoreEpoch.load(std::memory_order_seq_cst);
        if((before&1u)==0){auto candidate=controls(false,true);if(restoreEpoch.load(std::memory_order_seq_cst)==before)lastAudioControls=candidate;}
        auto p=lastAudioControls;if(forced)p.mix=0;return p;
    }
    void reset()override{
        if(!ready||!backend.api)return;
        auto p=audioControls();ready=backend.api->prepare(engine.data(),displayRate.load(),&p)!=0;
        recoveryRequired=false;renderOK=true;statusCode.store(ready?2:-2);
    }
    void run(juce::AudioBuffer<float>& b,bool forced)noexcept{
        juce::ScopedNoDenormals noDenormals;
        renderOK=true;
        if(b.getNumSamples()==0||b.getNumChannels()==0)return;
        auto fail=[&](int code){b.clear();renderOK=false;recoveryRequired=true;statusCode.store(code);};
        if(!ready||!backend.api||b.getNumChannels()!=2){fail(backend.api?-2:-1);return;}
        auto p=audioControls(forced);
        // No failed partially-written slice may reach the host. A failed
        // render invalidates the wet history; reinitialise before recovery.
        if(recoveryRequired){
            ready=backend.api->prepare(engine.data(),displayRate.load(),&p)!=0;
            if(!ready){fail(-2);return;}recoveryRequired=false;
        }
        if(!backend.api->process(engine.data(),b.getWritePointer(0),b.getWritePointer(1),unsigned(b.getNumSamples()),&p)){fail(-3);return;}
        // Emergency numeric-fault rejection, NOT a loudness limiter.
        // 64 FS (+36.1 dBFS) is a provisional generous numeric headroom bound.
        for(int ch=0;ch<2;++ch){auto* values=b.getReadPointer(ch);for(int i=0;i<b.getNumSamples();++i)
            if(!std::isfinite(values[i])||std::abs(values[i])>64.f){fail(-3);return;}}
        statusCode.store(2);
    }
    void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& m)override{m.clear();run(b,false);}
    void processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer& m)override{m.clear();run(b,true);}
    juce::AudioProcessorParameter* getBypassParameter()const override{return bypass;}
    bool hasEditor()const override{return true;}
    juce::AudioProcessorEditor* createEditor()override;
    uint64_t recallRevision()const noexcept{return restoreEpoch.load(std::memory_order_seq_cst);}
    bool beginAutomationGroup(uint64_t revision)noexcept{
        if((revision&1u)||recallRevision()!=revision)return false;
        if(parameterWriter.test_and_set(std::memory_order_acquire))return false;
        if(recallRevision()!=revision){parameterWriter.clear(std::memory_order_release);return false;}
        automationEpoch.fetch_add(1,std::memory_order_seq_cst);
        return true;
    }
    void endAutomationGroup()noexcept{
        automationEpoch.fetch_add(1,std::memory_order_seq_cst);
        parameterWriter.clear(std::memory_order_release);
    }
    void getStateInformation(juce::MemoryBlock& b)override{
        b.reset();
        // State loading and serialization are non-realtime. Only these two
        // operations share this mutex; the audio thread never takes it.
        const std::lock_guard<std::mutex> serial(restoreMutex);
        std::array<float,54> values{};
        if(cached.size()+2!=values.size())return;
        const auto limit=std::chrono::steady_clock::now()+std::chrono::milliseconds(100);
        bool captured=false;
        do{
            const auto before=automationEpoch.load(std::memory_order_seq_cst);
            if((before&1u)==0){
                values[0]=plain(selected);
                values[1]=plain(bypass);
                for(size_t i=0;i<cached.size();++i)values[i+2]=plain(cached[i]);
                if(automationEpoch.load(std::memory_order_seq_cst)==before){captured=true;break;}
            }
            std::this_thread::yield();
        }while(std::chrono::steady_clock::now()<limit);
        // Fail closed rather than write a torn or stale project snapshot.
        if(!captured)return;
        juce::ValueTree snapshot("ZPlaneState");
        auto add=[&](const juce::String& id,float v){
            juce::ValueTree child("PARAM");
            child.setProperty("id",id,nullptr);
            child.setProperty("value",double(v),nullptr);
            snapshot.appendChild(child,nullptr);
        };
        add("filter",values[0]);add("bypass",values[1]);
        for(size_t i=0;i<definitions.size();++i)add(definitions[i].id,values[i+2]);
        if(auto xml=snapshot.createXml())copyXmlToBinary(*xml,b);
    }
    bool restoreState(const void* data,int bytes){
        // Validate the complete legacy APVTS XML before changing any live parameter.
        if(!data||bytes<9||bytes>1024*1024)return false;
        const auto* raw=static_cast<const unsigned char*>(data);
        if(juce::ByteOrder::littleEndianInt(raw)!=0x21324356u
           ||juce::ByteOrder::littleEndianInt(raw+4)!=unsigned(bytes-9)||raw[bytes-1]!=0)return false;
        auto xml=getXmlFromBinary(data,bytes);if(!xml)return false;
        auto state=juce::ValueTree::fromXml(*xml);
        if(!state.hasType("ZPlaneState")||state.getNumChildren()!=int(definitions.size()+2))return false;
        std::array<bool,54> seen{};
        std::array<float,54> restored{};
        for(const auto& child:state){
            if(!child.hasType("PARAM")||child.getNumChildren()!=0||!child.hasProperty("id")||!child.hasProperty("value"))return false;
            auto id=child.getProperty("id").toString();
            size_t index=0;float low=0,high=0,interval=1;
            if(id=="filter"){index=0;high=55;}
            else if(id=="bypass"){index=1;high=1;}
            else{
                auto it=std::find_if(definitions.begin(),definitions.end(),[&](const Spec& d){return d.id==id;});
                if(it==definitions.end())return false;
                index=size_t(it-definitions.begin())+2;low=it->low;high=it->high;interval=it->interval;
            }
            if(index>=seen.size()||seen[index])return false;
            const auto v=child.getProperty("value").toString().toStdString();float value=0;
            const auto result=std::from_chars(v.data(),v.data()+v.size(),value);
            if(result.ec!=std::errc{}||result.ptr!=v.data()+v.size()||!std::isfinite(value)||value<low||value>high)return false;
            if(interval>0&&std::abs((value-low)/interval-std::round((value-low)/interval))>1.e-5f)return false;
            seen[index]=true;restored[index]=value;
        }
        if(!std::all_of(seen.begin(),seen.end(),[](bool v){return v;}))return false;
        const std::lock_guard<std::mutex> serial(restoreMutex);
        // No waiting on the audio thread. Recall is a non-RT operation;
        // it must acquire the writer gate before mutating any parameter.
        const auto limit=std::chrono::steady_clock::now()+std::chrono::milliseconds(100);
        while(parameterWriter.test_and_set(std::memory_order_acquire)){
            if(std::chrono::steady_clock::now()>=limit)return false;
            std::this_thread::yield();
        }
        struct Epoch {
            std::atomic<uint64_t>& value;
            std::atomic_flag& writer;
            Epoch(std::atomic<uint64_t>& v,std::atomic_flag& w):value(v),writer(w){value.fetch_add(1,std::memory_order_seq_cst);}
            ~Epoch(){value.fetch_add(1,std::memory_order_seq_cst);writer.clear(std::memory_order_release);}
        } transaction(restoreEpoch,parameterWriter);
        // APVTS's listener cache intentionally does not receive audio-rate
        // automation. Restore the authoritative parameter objects themselves.
        selected->setValueNotifyingHost(selected->convertTo0to1(restored[0]));
        bypass->setValueNotifyingHost(bypass->convertTo0to1(restored[1]));
        for(size_t i=0;i<cached.size();++i)
            cached[i]->setValueNotifyingHost(cached[i]->convertTo0to1(restored[i+2]));
        return true;
    }
    void setStateInformation(const void* data,int bytes)override{(void)restoreState(data,bytes);}
    juce::AudioProcessorValueTreeState& parameters() noexcept{return params;}
    const std::vector<Spec>& parameterSpecs()const noexcept{return definitions;}
    int status()const noexcept{return statusCode.load();}
    double rate()const noexcept{return displayRate.load();}
    double response(const ZPControls& p,double hz,double sr)const noexcept{return backend.api?backend.api->response(&p,hz,sr):-1.;}
};
class ParamControl final:public juce::Component {
    juce::Slider slider;
    juce::Label label;
    juce::RangedAudioParameter* parameter{};
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
public:
    ParamControl(Processor& p,const Spec& d,bool rotary){
        parameter=p.parameters().getParameter(d.id);
        label.setText(d.label.replace("Section ","S"),juce::dontSendNotification);
        label.setJustificationType(juce::Justification::centred);
        label.setFont(juce::Font(12.f));
        label.setColour(juce::Label::textColourId,juce::Colour(0xffc7d1dc));
        addAndMakeVisible(label);addAndMakeVisible(slider);
        const bool dense=d.id.startsWith("designer");
        slider.setSliderStyle(dense?juce::Slider::LinearHorizontal:(rotary?juce::Slider::RotaryHorizontalVerticalDrag:juce::Slider::LinearVertical));
        slider.setTextBoxStyle(dense?juce::Slider::TextBoxRight:juce::Slider::TextBoxBelow,false,dense?38:64,20);
        slider.setDoubleClickReturnValue(true,d.initial,juce::ModifierKeys::ctrlModifier);
        slider.setName(d.label);
        slider.setTooltip(d.label+" — double click or Ctrl-click to reset");
        attachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.parameters(),d.id,slider);
    }
    void resized()override{auto b=getLocalBounds();label.setBounds(b.removeFromTop(20));slider.setBounds(b.reduced(2));}
    void title(const juce::String& s){label.setText(s,juce::dontSendNotification);}
    void cancelTextEdit(){slider.hideTextBox(true);}
    void refresh(){
        bool editing=false;
        for(auto* child:slider.getChildren())if(auto* label=dynamic_cast<juce::Label*>(child))editing|=label->isBeingEdited();
        if(parameter&&!slider.isMouseButtonDown()&&!editing)slider.setValue(parameter->convertFrom0to1(parameter->getValue()),juce::dontSendNotification);
    }
};
class Editor final:public juce::AudioProcessorEditor,private juce::Timer {
    Processor& proc;
    juce::LookAndFeel_V4 look;
    juce::ComboBox selector;
    juce::ToggleButton bypassButton{"BYPASS"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> selectorAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttachment;
    juce::TabbedComponent tabs{juce::TabbedButtonBar::TabsAtTop};
    juce::Component mainPage,programPage;
    std::vector<std::unique_ptr<ParamControl>> controls;
    juce::TooltipWindow tips{this,600};
    unsigned shownFilter=999;
    uint64_t editorRevision=0;
    void updateProgramControls(){
        const auto f=proc.controls().filter;
        if(f==shownFilter)return;shownFilter=f;
        const bool dual=f>=18&&f<=20, shelf=f==21, designer=f==22;
        const char* dualNames[]={"A Freq 1","B Freq 1","Q 1","A Freq 2","B Freq 2","Q 2"};
        const char* shelfNames[]={"A Freq","A Width","A Gain","B Freq","B Width","B Gain"};
        for(unsigned i=0;i<6;++i){controls[16+i]->setEnabled(dual||shelf);controls[16+i]->title(shelf?shelfNames[i]:dualNames[i]);}
        for(unsigned i=22;i<52;++i)controls[i]->setEnabled(designer);
    }
public:
    Editor(Processor& p):AudioProcessorEditor(p),proc(p){
        look.setColour(juce::Slider::rotarySliderFillColourId,juce::Colour(0xff63c5c6));
        look.setColour(juce::Slider::rotarySliderOutlineColourId,juce::Colour(0xff3d4854));
        look.setColour(juce::Slider::thumbColourId,juce::Colour(0xffc6d5de));
        look.setColour(juce::Slider::trackColourId,juce::Colour(0xff4aadb4));
        look.setColour(juce::Slider::backgroundColourId,juce::Colour(0xff303840));
        look.setColour(juce::Slider::textBoxBackgroundColourId,juce::Colour(0xff161c22));
        look.setColour(juce::Slider::textBoxOutlineColourId,juce::Colour(0xff424a51));
        look.setColour(juce::Slider::textBoxTextColourId,juce::Colour(0xffe6edf2));
        look.setColour(juce::ComboBox::backgroundColourId,juce::Colour(0xff242e36));
        look.setColour(juce::ComboBox::textColourId,juce::Colour(0xffe6edf2));
        setLookAndFeel(&look);
        auto* choices=dynamic_cast<juce::AudioParameterChoice*>(proc.parameters().getParameter("filter"));
        if(choices)for(int i=0;i<choices->choices.size();++i)selector.addItem(choices->choices[i],i+1);
        selector.setName("Filter");
        addAndMakeVisible(selector);addAndMakeVisible(bypassButton);
        selectorAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc.parameters(),"filter",selector);
        bypassAttachment=std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.parameters(),"bypass",bypassButton);
        const auto& specs=proc.parameterSpecs();
        for(unsigned i=0;i<specs.size();++i){
            auto c=std::make_unique<ParamControl>(proc,specs[i],i<8||i<22);
            (i<16?mainPage:programPage).addAndMakeVisible(*c);controls.push_back(std::move(c));
        }
        tabs.addTab("FILTER & MODULATION",juce::Colour(0xff1d242b),&mainPage,false);
        tabs.addTab("PROGRAMMABLE FILTERS",juce::Colour(0xff1d242b),&programPage,false);
        addAndMakeVisible(tabs);
        setResizable(true,true);setResizeLimits(800,650,1600,1300);getConstrainer()->setFixedAspectRatio(1000./820.);
        setSize(1000,820);editorRevision=proc.recallRevision();updateProgramControls();startTimerHz(15);
    }
    ~Editor()override{stopTimer();tabs.clearTabs();setLookAndFeel(nullptr);}
    void resized()override{
        const int w=getWidth(),h=getHeight(),displayHeight=int(h*.29);
        selector.setBounds(16,54,w-158,32);bypassButton.setBounds(w-127,54,112,32);
        tabs.setBounds(12,displayHeight+102,w-24,h-displayHeight-116);
        auto arrange=[&](juce::Component& page,unsigned first,unsigned count,int y,int ht){
            const int width=page.getWidth();for(unsigned i=0;i<count;++i){int x0=int(i)*width/int(count),x1=int(i+1)*width/int(count);controls[first+i]->setBounds(x0+3,y,x1-x0-6,ht);}
        };
        const int mh=mainPage.getHeight();
        arrange(mainPage,0,8,2,mh*49/100);arrange(mainPage,8,8,mh*50/100,mh*49/100);
        const int ph=programPage.getHeight();
        arrange(programPage,16,6,0,ph/3);
        // Six designer sections, each with a row of five controls, on a 6-column grid.
        const int pw=programPage.getWidth();
        for(unsigned s=0;s<6;++s){int x0=int(s)*pw/6,x1=int(s+1)*pw/6;for(unsigned j=0;j<5;++j){
            int yy=ph/3+int(j)*(ph-ph/3)/5,yn=ph/3+int(j+1)*(ph-ph/3)/5;
            controls[22+s*5+j]->setBounds(x0+2,yy,x1-x0-4,yn-yy);
        }}
    }
    void timerCallback()override{
        const auto revision=proc.recallRevision();
        if(revision&1u)return;
        if(revision!=editorRevision){for(auto& c:controls)c->cancelTextEdit();editorRevision=revision;}
        // GUI reads the authoritative atomics on the message thread, never via audio-thread listeners.
        if(!selector.isPopupActive())selector.setSelectedId(int(proc.controls().filter)+1,juce::dontSendNotification);
        if(!bypassButton.isDown())if(auto* p=proc.getBypassParameter())bypassButton.setToggleState(p->getValue()>=.5f,juce::dontSendNotification);
        for(auto& c:controls)c->refresh();
        updateProgramControls();repaint(0,0,getWidth(),int(getHeight()*.29)+100);
    }
    void paint(juce::Graphics& g)override{
        g.fillAll(juce::Colour(0xff171b21));
        g.setColour(juce::Colour(0xffe0e8ed));g.setFont(26.f);g.drawText("125A Z-PLANE",16,10,getWidth()-32,32,juce::Justification::centredLeft);
        const int s=proc.status();const auto label=s==-1?"Private DSP module missing":s==-2?"Unsupported sample rate / initialization failed":s==-3?"DSP input or processing fault":s==2?"DSP active":"DSP not prepared";
        g.setColour(s<0?juce::Colours::orange:juce::Colours::lightgrey);g.setFont(12.f);g.drawText(label,16,88,getWidth()-32,16,juce::Justification::centredLeft);
        juce::Rectangle<float> area(16,110,float(getWidth()-32),float(int(getHeight()*.29)-16));
        g.setColour(juce::Colour(0xff0c1016));g.fillRoundedRectangle(area,4.f);
        auto plot=area.reduced(34.f,16.f);plot.removeFromBottom(10.f);
        const double sr=proc.rate(),maxHz=std::min(20000.,sr*.49);if(s<0||maxHz<=20.)return;
        auto fx=[&](double hz){return plot.getX()+plot.getWidth()*float(std::log(hz/20.)/std::log(maxHz/20.));};
        auto fy=[&](double db){return plot.getBottom()-plot.getHeight()*float((db+48.)/72.);};
        g.setFont(10.f);
        for(double db:{-48.,-36.,-24.,-12.,0.,12.,24.}){g.setColour(juce::Colour(db==0?0xff52616d:0xff27343e));g.drawHorizontalLine(int(fy(db)),plot.getX(),plot.getRight());g.setColour(juce::Colours::lightgrey);g.drawText(juce::String(int(db)),int(area.getX()),int(fy(db))-7,30,14,juce::Justification::centredRight);}
        for(double hz:{20.,50.,100.,200.,500.,1000.,2000.,5000.,10000.,20000.})if(hz<=maxHz){float x=fx(hz);g.setColour(juce::Colour(0xff27343e));g.drawVerticalLine(int(x),plot.getY(),plot.getBottom());g.setColour(juce::Colours::lightgrey);g.drawText(hz>=1000?juce::String(hz/1000.,0)+"k":juce::String(int(hz)),int(x)-17,int(plot.getBottom())+1,34,13,juce::Justification::centred);}
        auto p=proc.controls();juce::Path path;bool started=false;
        for(int i=0;i<=200;++i){
            const double hz=20.*std::pow(maxHz/20.,double(i)/200.);
            const double amp=proc.response(p,hz,sr);
            if(!std::isfinite(amp)||amp<0){started=false;continue;}
            const double db=std::clamp(20.*std::log10(std::max(amp,1e-8)),-48.,24.);
            if(started)path.lineTo(fx(hz),fy(db));else{path.startNewSubPath(fx(hz),fy(db));started=true;}
        }
        g.setColour(juce::Colour(0xff63c5c6));g.strokePath(path,juce::PathStrokeType(2.f));
        g.setColour(juce::Colours::lightgrey);g.drawText("STATIC TARGET RESPONSE",area.toNearestInt().reduced(8),juce::Justification::topRight);
    }
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}
namespace juce {
bool zpSupportsRate(double rate)noexcept{return ::zpSupportedRate(rate);}
bool zpPrepared(AudioProcessor& p)noexcept{auto* x=dynamic_cast<Processor*>(&p);return x&&x->isPrepared();}
bool zpRenderSucceeded(AudioProcessor& p)noexcept{auto* x=dynamic_cast<Processor*>(&p);return x&&x->lastRenderSucceeded();}
uint64_t zpRecallRevision(AudioProcessor& p)noexcept{
    if(auto* proc=dynamic_cast<Processor*>(&p))return proc->recallRevision();
    return 1;
}
bool zpBeginAutomationGroup(AudioProcessor& p,uint64_t revision)noexcept{
    if(auto* proc=dynamic_cast<Processor*>(&p))return proc->beginAutomationGroup(revision);
    return false;
}
void zpEndAutomationGroup(AudioProcessor& p)noexcept{
    if(auto* proc=dynamic_cast<Processor*>(&p))proc->endAutomationGroup();
}
bool zpRestoreValidatedState(AudioProcessor& p,const void* bytes,int size){
    auto* proc=dynamic_cast<Processor*>(&p);
    return proc&&proc->restoreState(bytes,size);
}
}
