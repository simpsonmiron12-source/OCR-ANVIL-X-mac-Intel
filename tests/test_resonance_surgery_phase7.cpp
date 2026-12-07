#include "../src/dsp/ResonanceSurgery.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <algorithm>
using ocr::rupture::ResonanceSurgery;
static constexpr double pi=3.141592653589793;
static double rmsTone(bool on,int mode,float q=5.f,float cut=100.f,double frequency=440.,bool onset=false){
    ResonanceSurgery s;s.prepare(48000.);
    ResonanceSurgery::Settings cfg;
    cfg.enabled=on;cfg.mode=mode;cfg.amount=cut;cfg.q=q;cfg.center1=440.f;cfg.center2=900.f;
    cfg.mix=100.f;cfg.attackProtectMs=20.f;cfg.sensitivity=100.f;
    s.setSettings(cfg);
    double energy=0.;int count=0;
    for(int i=0;i<48000;++i){
        float a=.25f*std::sin(float(2*pi*frequency*i/48000.));
        float b=a;
        s.process(a,b,onset && i==0);
        assert(std::isfinite(a)&&std::isfinite(b));
        if(i>24000){energy+=a*a;++count;}
    }
    return std::sqrt(energy/std::max(1,count));
}
int main(){
    const auto bypass=rmsTone(false,1);
    const auto full=rmsTone(true,1);
    const auto zero=rmsTone(true,1,5.f,0.f);
    printf("manual: bypass=%f cutoff=%f zero=%f\n",bypass,full,zero);
    assert(full<bypass*.76); // audible cut at tuned frequency
    assert(std::abs(zero-bypass)<1.e-4); // amount zero reproduces dry exactly
    const auto offTone=rmsTone(true,1,5.f,100.f,2900.);
    const auto unprocessed=rmsTone(false,1,5.f,100.f,2900.);
    printf("off-target: %f / %f\n",offTone,unprocessed);
    assert(offTone>unprocessed*.89);
    const auto autoMode=rmsTone(true,0,5.f,100.f,440.);
    printf("auto: %f versus %f\n",autoMode,bypass);
    assert(autoMode<bypass*.88);
    // Stereo linked: equal channel inputs must remain equal under processing.
    ResonanceSurgery s;s.prepare(44100.);
    auto cfg=ResonanceSurgery::Settings{};cfg.enabled=true;cfg.mode=1;cfg.center1=500.f;
    cfg.center2=900.f;cfg.amount=80.f;s.setSettings(cfg);
    for(int i=0;i<40000;++i){float a=.1f*std::sin(float(2*pi*500*i/44100.));float b=a;
       s.process(a,b,i%18000==0);assert(std::abs(a-b)<1e-5f);}
    auto meter=s.meter();assert(meter.frequency1>200 && meter.reduction1Db>=0);
    puts("Phase 07 resonance surgery tests: PASS");
}
