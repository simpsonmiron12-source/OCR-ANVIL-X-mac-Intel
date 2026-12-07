// Optional native JUCE integration probe. Unlike the portable tests this calls
// the actual processor factory, host parameters and oversampled processBlock.
#include <juce_audio_utils/juce_audio_utils.h>
#include <vector>
#include <memory>
#include <cmath>
#include <cstdio>
#include <stdexcept>
extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
static void set(juce::AudioProcessor& p,const char* id,float value){
    for(auto* param:p.getParameters()){
        auto* ranged=dynamic_cast<juce::RangedAudioParameter*>(param);
        if(ranged && ranged->paramID==id){ranged->setValueNotifyingHost(ranged->convertTo0to1(value));return;}
    }
    throw std::runtime_error(id);
}
static std::vector<float> render(int mode,float amount,float frequency){
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
    for(auto id:{"punchOn","bodyOn","boostOn","heatOn","clipOn","widthOn","filterOn","eqOn","mbOn","dynamicsOn","exciterOn","limiterOn","hitAdaptOn","subForgeOn","impactOn","resonanceOn","subLock","bypass","tight","gritReference"})set(*p,id,0);
    set(*p,"input",0);set(*p,"output",-6);set(*p,"mix",100);set(*p,"sizzleOn",1);set(*p,"sizzleParallel",1);set(*p,"sizzleMode",float(mode));set(*p,"sizzle",amount);set(*p,"grit",85);set(*p,"air",45);set(*p,"gritTexture",65);set(*p,"gritRattle",70);set(*p,"gritSubProtect",90);set(*p,"gritLevelMatch",1);
    constexpr double sr=48000; constexpr int block=256;
    p->setRateAndBufferSizeDetails(sr,block);p->prepareToPlay(sr,block);
    juce::AudioBuffer<float> buffer(2,block);juce::MidiBuffer midi;std::vector<float> output;
    for(int i=0;i<160;++i){for(int j=0;j<block;++j){float x=.25f*std::sin(float(6.283185307179586*frequency*(i*block+j)/sr));buffer.setSample(0,j,x);buffer.setSample(1,j,x);}p->processBlock(buffer,midi);if(i>=80)for(int j=0;j<block;++j){const auto y=buffer.getSample(0,j);if(!std::isfinite(y))throw std::runtime_error("nonfinite sample");output.push_back(y);}}
    p->releaseResources();return output;
}
int main(){juce::ScopedJuceInitialiser_GUI gui;try{for(float f:{33.f,3150.f})for(int mode=0;mode<3;++mode){auto a=render(mode,0,f),b=render(mode,100,f);double e=0;for(size_t i=0;i<a.size();++i){double d=a[i]-b[i];e+=d*d;}double rms=std::sqrt(e/a.size());std::printf("Native processBlock %.0f Hz mode %d output delta RMS %.7f\n",f,mode,rms);if(rms<.0004)throw std::runtime_error("Sizzle mode output delta too small");}return 0;}catch(const std::exception& e){std::fprintf(stderr,"Probe failed: %s\n",e.what());return 1;}}
