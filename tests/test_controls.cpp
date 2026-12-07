// Verify each primary DSP module audibly changes the waveform.
#include "../src/dsp/RuptureEngine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace ocr::rupture;
struct Signal {float l,r;};
std::vector<Signal> makeInput() {
    constexpr int rate=192000;
    std::vector<Signal> result;result.reserve(rate);
    uint32_t rng=0xAB0137U;
    for(int i=0;i<rate;++i){
        const int pos=i%(rate/5);
        const float a=std::exp(-float(pos)/12500.f);
        const float b=std::exp(-float(pos)/5100.f);
        const float sub=.67f*a*std::sin(6.28318530718f*(48.0f*i/rate));
        rng=rng*1664525u+1013904223u;
        const float noise=float((rng>>8)&65535)/32768.f-1.f;
        const float snare=(0.42f*b*noise)+.21f*b*std::sin(6.28318530718f*(220.0f*i/rate));
        const float h=.13f*noise*std::sin(float(i)/810.f);
        result.push_back({sub+snare+h,sub+snare*.83f-h*.6f});
    }
    return result;
}
std::vector<Signal> render(const std::vector<Signal>& input,Settings s){
    Engine e;e.prepare(192000.0);e.setSettings(s);e.reset();
    auto out=input;
    for(auto& p:out) e.process(p.l,p.r);
    return out;
}
double averageDifference(const std::vector<Signal>& a,const std::vector<Signal>& b){
    double diff=0;for(size_t i=0;i<a.size();++i)
        diff+=std::abs(double(a[i].l-b[i].l))+std::abs(double(a[i].r-b[i].r));
    return diff / (2*a.size());
}
int main(){
    const auto input=makeInput();
    Settings base;
    base.lowPunch=base.highPunch=base.body=base.tight=base.boost=base.sizzle=0;
    base.heatDb=0;base.heatMode=0;base.clipOn=0;base.width=1;base.subLock=0;
    const auto reference=render(input,base);
    int failures=0;
    const auto check=[&](const char* name,Settings s){
        const auto test=render(input,s);
        const auto delta=averageDifference(reference,test);
        const bool pass=delta>0.00005;
        std::printf("%-17s delta %.7f  %s\n",name,delta,pass?"PASS":"FAIL");
        if(!pass)++failures;
    };
    auto p=base;p.lowPunch=1.2f;check("LOW PUNCH",p);
    p=base;p.highPunch=1.2f;check("HIGH PUNCH",p);
    p=base;p.body=1;check("BODY",p);
    p=base;p.tight=1;check("TIGHT",p);
    p=base;p.boost=1;check("BOOST",p);
    p=base;p.sizzle=1;check("SIZZLE",p);
    p=base;p.heatMode=1;p.heatDb=14;check("WARM SATURATION",p);
    p=base;p.heatMode=2;p.heatDb=14;check("GRIT SATURATION",p);
    p=base;p.heatMode=3;p.heatDb=14;check("FOLD SATURATION",p);
    p=base;p.clipOn=1;p.clipDriveDb=12;p.ceilingDb=-3;check("CLIPPER",p);
    p=base;p.width=1.9;check("WIDTH",p);
    p=base;p.subLock=1;check("SUB LOCK",p);
    if(failures){std::printf("%d processing controls had no measurable effect\n",failures);return 1;}
    return 0;
}
