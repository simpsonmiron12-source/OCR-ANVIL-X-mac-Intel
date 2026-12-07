// OCR Audio v0.17.3 regression: no free-running/noise-derived Sizzle sound.
// The attack, timbre, phase and silence must follow the incoming 808 waveform.
#include "../src/dsp/AnvilModules.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace ocr::rupture;
constexpr double pi=3.14159265358979323846;
static AnvilSettings setting(int style) {
    AnvilSettings s;
    s.parallelSizzle=false;s.boostOn=false;s.sizzleOn=true;s.sizzleAmount=85.f;
    s.sizzleMode=0;s.gritStyle=style;s.grit=74.f;s.air=30.f;
    s.gritTexture=75.f;s.gritRattle=80.f;
    s.gritSubProtect=105.f;s.gritLevelMatch=true;
    return s;
}
static double harmonic(const std::vector<float>& x,double fs,double freq) {
    double s=0,c=0;
    for(size_t i=0;i<x.size();++i){
        const double a=2*pi*freq*static_cast<double>(i)/fs;
        s+=x[i]*std::sin(a);c+=x[i]*std::cos(a);
    }
    return 2*std::hypot(s,c)/x.size();
}
int main(){
    constexpr double rate=384000.,frequency=40.;
    constexpr int period=int(rate/frequency);
    const int n=int(rate*.7),skip=int(rate*.30);
    for(int style=0;style<=1;++style){
        AnvilModules stage;
        stage.prepare(rate);stage.setSettings(setting(style),true);
        std::vector<float> late;late.reserve(n-skip);
        double periodicError=0,signalEnergy=0,lowEnergy=0;
        std::vector<float> buffer(n);
        for(int i=0;i<n;++i){
            const float input=.22f*float(std::sin(2*pi*frequency*i/rate));
            float left=input,right=input;
            stage.pre(left,right);
            assert(std::isfinite(left)&&std::isfinite(right));
            assert(std::abs(left-right)<1e-6f); // mono bass remains mono
            buffer[i]=left;
            if(i>=skip)late.push_back(left);
        }
        // Precisely periodic steady-state output. Free-running random hiss
        // cannot align between successive cycles of the same 808.
        for(int i=skip+period;i<n;++i){
            const double a=buffer[i], b=buffer[i-period];
            periodicError+=(a-b)*(a-b);
            signalEnergy+=a*a;
        }
        const double periodicRatio=std::sqrt(periodicError/std::max(1.e-12,signalEnergy));
        const double f0=harmonic(late,rate,frequency);
        const double h5=harmonic(late,rate,frequency*5);
        const double h7=harmonic(late,rate,frequency*7);
        const double h13=harmonic(late,rate,frequency*13);
        std::printf("%s: f0 %.4f h5 %.4f h7 %.4f h13 %.4f periodic error %.6f\n",
                    style?"TRUNK":"CLEAN",f0,h5,h7,h13,periodicRatio);
        assert(std::abs(f0-.22)<.02); // preserve 808 fundamental
        assert(h5+h7+h13>.008); // pitched, audible harmonics
        assert(periodicRatio<.012); // waveform-locked rather than noise-like
        (void)lowEnergy;
        // Fresh silence must not produce any output, even if RATTLE=100%.
        AnvilModules quiet;quiet.prepare(rate);
        auto settings=setting(style);settings.gritRattle=100;
        quiet.setSettings(settings,true);
        for(int i=0;i<6000;++i){float l=0,r=0;quiet.pre(l,r);assert(l==0.f && r==0.f);}
    }
    // No GRIT enabled must leave input absolutely untouched by this stage.
    AnvilModules dry;dry.prepare(rate);
    auto off=setting(1);off.sizzleAmount=0;dry.setSettings(off,true);
    for(int i=0;i<3000;++i){const float v=float(.17*std::sin(2*pi*40*i/rate));
        float l=v,r=v;dry.pre(l,r);assert(std::abs(l-v)<1e-6f);assert(std::abs(r-v)<1e-6f);}
    std::puts("GRIT v0.17.3 no-noise / pitch-lock / mono / bypass: PASS");
}
