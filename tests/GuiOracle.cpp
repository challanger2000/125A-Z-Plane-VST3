// Actual JUCE widgets linked to production shared-code target, not a GUI model.
// Synthetic backend only. No OS mouse dispatch/DAW or private DSP claim.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
#include "../host/GuiStyle.h"
#include "../host/MetalPanelJUCE.hpp"
extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace {
void require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
struct Spec{juce::String id;float low,high,initial,interval;};
std::vector<Spec> expected(){
 std::vector<Spec> s{{"morph",0,1,.5,0},{"res",0,1,.5,0},{"mix",0,1,1,0},{"lfo_rate",.01f,20,.5,0},{"lfo_depth",0,1,0,0},{"env_depth",0,1,0,0},{"step_rate",.1f,40,2,0},{"step_depth",0,1,0,0}};
 for(int i=0;i<8;++i)s.push_back({"step"+juce::String(i),0,1,0,0});
 int d[]{32,96,64,32,96,64};for(int i=0;i<6;++i)s.push_back({"dyn"+juce::String(i),0,127,float(d[i]),1});
 int first[]{3,32,64,96,64};for(int i=0;i<6;++i)for(int j=0;j<5;++j)s.push_back({"designer"+juce::String(i)+"_"+juce::String(j),0,j==0?3.f:127.f,i==0?float(first[j]):0.f,1});
 s.push_back({"input_gain",-96,12,0,0});s.push_back({"output_gain",-96,12,0,0});
 return s;
}
juce::RangedAudioParameter& parameter(juce::AudioProcessor& p,const juce::String& id){
 for(auto* v:p.getParameters())if(auto* r=dynamic_cast<juce::RangedAudioParameter*>(v))if(r->paramID==id)return *r;
 throw std::runtime_error("parameter absent");
}
juce::Component* find(juce::Component& c,const juce::String& id){
 if(c.getComponentID()==id)return &c;for(auto* child:c.getChildren())if(auto* found=find(*child,id))return found;return nullptr;
}
template<class T> T* findType(juce::Component& c){if(auto* p=dynamic_cast<T*>(&c))return p;for(auto* ch:c.getChildren())if(auto* p=findType<T>(*ch))return p;return nullptr;}
float plain(juce::RangedAudioParameter& p){return p.convertFrom0to1(p.getValue());}
void set(juce::RangedAudioParameter& p,float value){p.setValueNotifyingHost(p.convertTo0to1(value));}
void refresh(){juce::Thread::sleep(75);juce::Timer::callPendingTimersSynchronously();}
juce::MouseEvent mouse(juce::Component& c,int flags,int clicks){
 auto pos=c.getLocalBounds().toFloat().getCentre();auto t=juce::Time::getCurrentTime();
 return {juce::Desktop::getInstance().getMainMouseSource(),pos,juce::ModifierKeys(flags),1.f,0.f,0.f,0.f,0.f,&c,&c,t,pos,t,clicks,false};
}
juce::Label& label(juce::Slider& s){
 for(auto* ch:s.getChildren())if(auto* p=dynamic_cast<juce::Label*>(ch))return *p;throw std::runtime_error("slider text label");
}
void edit(juce::Slider& s,const juce::String& value,bool commit){
 s.showTextBox();auto& l=label(s);require(l.getCurrentTextEditor()!=nullptr,"text editor open");l.getCurrentTextEditor()->setText(value,false);
 if(commit)l.hideEditor(false);
}
void equal(float a,float b,const char* s){require(std::abs(a-b)<2e-5f,s);}
}
int main(){try{
 juce::ScopedJuceInitialiser_GUI gui;std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());require(bool(p)&&p->getParameters().size()==56,"56 parameters");
 p->setRateAndBufferSizeDetails(48000,64);p->prepareToPlay(48000,64);
 auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());require(bool(editor),"editor");require(editor->getWidth()==800&&editor->getHeight()==656,"compact initial size");
 editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);editor->setVisible(true);
 auto* tabs=findType<juce::TabbedComponent>(*editor);require(tabs!=nullptr,"tabs");
 auto& filter=parameter(*p,"filter");auto& bypass=parameter(*p,"bypass");
 auto* combo=dynamic_cast<juce::ComboBox*>(find(*editor,"filter"));auto* button=dynamic_cast<juce::ToggleButton*>(find(*editor,"bypass"));require(combo&&button,"selector and bypass");
 auto* prev=dynamic_cast<juce::Button*>(find(*editor,"filter_prev"));auto* next=dynamic_cast<juce::Button*>(find(*editor,"filter_next"));require(prev&&next&&combo->getNumItems()==56,"filter navigation");
 require(!prev->isEnabled()&&next->isEnabled(),"initial boundary");
 for(unsigned i=1;i<=55;++i){require(static_cast<juce::Component&>(*next).keyPressed(juce::KeyPress(juce::KeyPress::returnKey)),"next button");equal(plain(filter),float(i),"next filter mapping");}
 refresh();require(!next->isEnabled()&&prev->isEnabled(),"upper boundary");
 for(int i=54;i>=0;--i){require(static_cast<juce::Component&>(*prev).keyPressed(juce::KeyPress(juce::KeyPress::returnKey)),"prev button");equal(plain(filter),float(i),"previous filter mapping");}
 refresh();require(!prev->isEnabled()&&next->isEnabled(),"lower boundary");
 for(unsigned i=1;i<=55;++i){require(combo->keyPressed(juce::KeyPress(juce::KeyPress::downKey)),"filter key");equal(plain(filter),float(i),"filter mapping");}
 for(int i=54;i>=0;--i){require(combo->keyPressed(juce::KeyPress(juce::KeyPress::upKey)),"filter key");equal(plain(filter),float(i),"filter mapping");}
 // Component exposes the public virtual keyboard callback. Dispatch still
 // reaches the production RevisionToggle override (synchronous on Return).
 auto& bypassKeyTarget=static_cast<juce::Component&>(*button);
 require(bypassKeyTarget.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)),"bypass key");equal(plain(bypass),1,"bypass on");
 require(bypassKeyTarget.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)),"bypass key");equal(plain(bypass),0,"bypass off");
 auto spec=expected();unsigned sliders=0;
 for(size_t i=0;i<spec.size();++i){auto& d=spec[i];
  if(i==0){tabs->setCurrentTabIndex(0);set(filter,1);refresh();}
  if(i==16){tabs->setCurrentTabIndex(1);set(filter,18);refresh();}
  if(i==22){set(filter,22);refresh();}
  auto* s=dynamic_cast<juce::Slider*>(find(*editor,d.id));require(s&&s->isEnabled(),"slider active");
  auto& v=parameter(*p,d.id);equal(float(s->getMinimum()),d.low,"range low");equal(float(s->getMaximum()),d.high,"range high");equal(float(s->getInterval()),d.interval,"interval");
  equal(v.convertFrom0to1(v.getDefaultValue()),d.initial,"parameter default");equal(float(s->getDoubleClickReturnValue()),d.initial,"slider default");
  float alternate=d.initial==d.high?d.low:d.high;
  s->setValue(alternate,juce::sendNotificationSync);equal(plain(v),alternate,"widget write");
  auto down=mouse(*s,juce::ModifierKeys::ctrlModifier|juce::ModifierKeys::leftButtonModifier,1);
  s->mouseDown(down);s->mouseUp(mouse(*s,juce::ModifierKeys::ctrlModifier,1));equal(plain(v),d.initial,"Ctrl reset");
  s->setValue(alternate,juce::sendNotificationSync);s->mouseDoubleClick(mouse(*s,juce::ModifierKeys::leftButtonModifier,2));equal(plain(v),d.initial,"double-click reset");
  ++sliders;
 }
 require(sliders==54,"54 slider coverage");
 // Inspect the real child textbox layout at both supported size extremes.
 // For every grid row compare baseline and size, not only configured style values.
 for(int width:{800,1600}){
  editor->setSize(width,width*82/100);
  for(int page:{0,1}){
   tabs->setCurrentTabIndex(page);set(filter,page?22:1);refresh();
   for(int first: (page?std::vector<int>{16,22,23,24,25,26}:std::vector<int>{0,8})){
    int baseline=-1;
    const int stride=first>=22?5:1,count=page?6:8;
    for(int k=0;k<count;++k){
     auto* v=dynamic_cast<juce::Slider*>(find(*editor,spec[first+k*stride].id));require(v,"layout slider");
     auto& field=label(*v);const auto bounds=editor->getLocalArea(&field,field.getLocalBounds());
     require(bounds.getWidth()==64&&bounds.getHeight()==20,"uniform actual value field");
     if(baseline<0)baseline=bounds.getBottom();else require(bounds.getBottom()==baseline,"value field baseline");
     require(v->findColour(juce::Slider::textBoxBackgroundColourId)==combo->findColour(juce::ComboBox::backgroundColourId),"field background");
     require(v->findColour(juce::Slider::textBoxOutlineColourId)==combo->findColour(juce::ComboBox::outlineColourId),"field outline");
    }
   }
  }
  for(int i:{52,53}){auto* v=dynamic_cast<juce::Slider*>(find(*editor,spec[i].id));require(v,"gain layout");auto& f=label(*v);require(f.getWidth()==64&&f.getHeight()==20,"gain field size");}
  require(combo->getHeight()==20&&prev->getHeight()==20&&next->getHeight()==20,"selector row height");
  require(combo->getBottom()==prev->getBottom()&&combo->getBottom()==next->getBottom(),"selector row baseline");
 }
 editor->setSize(800,656);
 // Verify the actual production tile's backing storage and every pixel.
 // Local test objects only; not a persistent graphics cache.
 for(auto base:{juce::Colour(0xff17191c),juce::Colour(0xff242629)}){
  auto tile=zpMetal::makeTile(base);
  require(tile.isValid()&&tile.getWidth()==12&&tile.getHeight()==12,"metal tile geometry");
  require(tile.getPixelData()->createType()->getTypeID()==juce::SoftwareImageType{}.getTypeID(),"metal tile is not software storage");
  for(int y=0;y<12;++y)for(int x=0;x<12;++x){
   int d=zpMetal::shade(x,y);
   auto ch=[d](int v){return juce::uint8(juce::jlimit(0,255,v+d));};
   require(tile.getPixelAt(x,y)==juce::Colour(ch(base.getRed()),ch(base.getGreen()),ch(base.getBlue())),"metal tile pixel changed");
  }
 }
 std::cout<<"PASS two software metal tiles, 288 exact pixels\n";
 for(int y=-24;y<24;++y)for(int x=-24;x<24;++x){require(zpMetal::shade(x,y)==zpMetal::shade(x+12,y)&&zpMetal::shade(x,y)==zpMetal::shade(x+1,y-1),"metal periodic diagonal profile");}
 tabs->setCurrentTabIndex(0);set(filter,1);refresh();auto& morph=parameter(*p,"morph");auto& mix=parameter(*p,"mix");
 auto* s=dynamic_cast<juce::Slider*>(find(*editor,"morph"));require(s,"morph");
 // Separate gain route with a discriminating synthetic transfer, then legacy migration.
 auto& inputGain=parameter(*p,"input_gain");auto& outputGain=parameter(*p,"output_gain");
 set(morph,.5f);set(mix,1);set(inputGain,-20);set(outputGain,-6);
 juce::AudioBuffer<float> trimAudio(2,64);for(int i=0;i<64;++i){trimAudio.setSample(0,i,.25f);trimAudio.setSample(1,i,-.125f);}juce::MidiBuffer trimMidi;p->processBlock(trimAudio,trimMidi);
 const float ig=float(std::pow(10.,double(plain(inputGain))/20.)),og=float(std::pow(10.,double(plain(outputGain))/20.));
 const float expected=.75f*ig*ig*og;for(int i=0;i<64;++i){require(std::abs(trimAudio.getSample(0,i)-.25f*expected)<1.e-7f,"input/output route left");require(std::abs(trimAudio.getSample(1,i)+.125f*expected)<1.e-7f,"input/output route right");}
 juce::MemoryBlock trimmed;p->getStateInformation(trimmed);auto legacyXml=juce::AudioProcessor::getXmlFromBinary(trimmed.getData(),int(trimmed.getSize()));require(bool(legacyXml),"trimmed XML");
 auto legacy=juce::ValueTree::fromXml(*legacyXml);require(legacy.getNumChildren()==56,"new state count");
 legacy.removeChild(55,nullptr);auto oneMissing=legacy.createXml();juce::MemoryBlock malformed;juce::AudioProcessor::copyXmlToBinary(*oneMissing,malformed);
 p->setStateInformation(malformed.getData(),int(malformed.getSize()));juce::MemoryBlock afterBad;p->getStateInformation(afterBad);require(afterBad==trimmed,"partial legacy rejected");
 legacy.removeChild(54,nullptr);auto legacyState=legacy.createXml();juce::MemoryBlock legacyBytes;juce::AudioProcessor::copyXmlToBinary(*legacyState,legacyBytes);
 p->setStateInformation(legacyBytes.getData(),int(legacyBytes.getSize()));equal(plain(inputGain),0,"legacy input unity");equal(plain(outputGain),0,"legacy output unity");equal(plain(morph),.5f,"legacy morph");
 p->setStateInformation(trimmed.getData(),int(trimmed.getSize()));equal(plain(inputGain),-20,"new input recall");equal(plain(outputGain),-6,"new output recall");
 p->setStateInformation(legacyBytes.getData(),int(legacyBytes.getSize()));refresh();
 require(s->getTextFromValue(.32)=="32 %","readable percent");
 edit(*s,"37.5 %",true);equal(plain(morph),.375f,"fresh text commit");
 // Recall changes mix but deliberately keeps morph equal. No timer is
 // serviced between opening text, recall, and committing the old edit.
 set(mix,.5);juce::MemoryBlock recalled;p->getStateInformation(recalled);require(recalled.getSize()>9,"saved state");set(mix,1);refresh();
 edit(*s,"87.5 %",false);p->setStateInformation(recalled.getData(),int(recalled.getSize()));
 auto& l=label(*s);require(l.getCurrentTextEditor()!=nullptr,"same-value recall retains actual editor until commit");l.hideEditor(false);
 equal(plain(morph),.375f,"stale text rejected");equal(plain(mix),.5f,"recall mix");
 refresh();s->startedDragging();s->setValue(.625,juce::sendNotificationSync);equal(plain(morph),.625f,"fresh drag");
 p->setStateInformation(recalled.getData(),int(recalled.getSize()));s->setValue(.875,juce::sendNotificationSync);s->stoppedDragging();equal(plain(morph),.375f,"stale drag rejected");
 refresh();equal(float(s->getValue()),.375f,"visible recall feedback");
 juce::AudioBuffer<float> audio(2,64);for(int i=0;i<64;++i){audio.setSample(0,i,.25f);audio.setSample(1,i,-.125f);}juce::MidiBuffer midi;p->processBlock(audio,midi);
 float gain=1.f-.5f*.5f*.375f;for(int i=0;i<64;++i){equal(audio.getSample(0,i),.25f*gain,"recall left PCM");equal(audio.getSample(1,i),-.125f*gain,"recall right PCM");}
 juce::MemoryBlock after;p->getStateInformation(after);require(after==recalled,"stale gestures altered saved state");
 editor->removeFromDesktop();editor.reset();p->releaseResources();
 std::cout<<"PASS actual JUCE 54 sliders range/default/write/Ctrl/double reset, 56 selector values and nav buttons, compact size, gain route and legacy state, bypass, same-value text and drag recall, saved state and stereo PCM\n";return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL GUI "<<e.what()<<"\n";return 1;}}
