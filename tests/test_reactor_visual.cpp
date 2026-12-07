#include "../src/dsp/ReactorTelemetry.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
using namespace ocr::rupture::reactor_visual;
int main(){
    assert(levelFromRms(0.f)==0.f);
    assert(levelFromRms(-2.f)==0.f);
    assert(levelFromRms(std::numeric_limits<float>::quiet_NaN())==0.f);
    assert(levelFromRms(.01f)>0.35f && levelFromRms(.01f)<.42f);
    assert(levelFromRms(.5f)>.95f);
    assert(levelFromRms(.5f)>levelFromRms(.05f));
    const auto rise=smooth(.0f,1.f,.66f,.11f);
    const auto fall=smooth(1.f,0.f,.66f,.11f);
    assert(rise>.6f && fall>.85f && fall<1.f);
    assert(spectralStrength(0.f)==0.f);
    assert(spectralStrength(.5f)>spectralStrength(.005f));
    for(float sampleRate:{44100.f,48000.f,96000.f}){
        float prior=0;
        for(std::size_t i=0;i<48;++i){
            const auto hz=bandFrequency(i,48,sampleRate);
            assert(hz>=35.f && hz<=sampleRate*.5f);
            assert(i==0||hz>=prior); prior=hz;
            const auto b=binIndex(hz,sampleRate,2048);
            assert(b>=1 && b+2<1024);
        }
    }
    std::cout<<"48 real-output FFT bands, idle decay, transient attack, mapping: PASS\n";
}
