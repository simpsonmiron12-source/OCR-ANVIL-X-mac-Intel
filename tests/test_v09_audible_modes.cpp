// v0.9: Real, deterministic signal-change tests on a low-end kick, 808 & snare.
#include "../src/dsp/AnvilModules.h"
#include "../src/dsp/RuptureEngine.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
using namespace ocr::rupture;
struct Frame {float l,r;};
static constexpr int fs=384000;
static std::vector<Frame> input(){
    std::vector<Frame> v;v.reserve(fs/2);
    unsigned rnd=0x123abc;
    for(int i=0;i<fs/2;++i){
        const double t=double(i)/fs;
        const double hit=std::fmod(t,.125);
        rnd=rnd*1664525U+1013904223U;
        const float n=(float((rnd>>7)&65535)/32767.5f-1.f);
        const float kick=.29f*std::sin(float(6.283185307*54*t))*std::exp(-float(hit)*8.f);
        const float snare=.11f*n*std::exp(-float(hit)*145.f);
        const float h=.04f*std::sin(float(6.283185307*5000*t));
        v.push_back({kick+snare+h,kick+.75f*snare+.6f*h});
    }
    return v;
}
static std::vector<Frame> renderAdvanced(const std::vector<Frame>& in,AnvilSettings s){
    AnvilModules a;a.prepare(fs);a.setSettings(s);
    auto out=in;
    for(auto &v:out){a.pre(v.l,v.r);a.post(v.l,v.r);assert(std::isfinite(v.l));assert(std::isfinite(v.r));}
    return out;
}
static double diff(const std::vector<Frame>& a,const std::vector<Frame>& b){
    double total=0;
    for(size_t i=0;i<a.size();++i)total+=std::abs(a[i].l-b[i].l)+std::abs(a[i].r-b[i].r);
    return total/(2*a.size());
}
int main(){
    const auto in=input();
    AnvilSettings base;
    base.boostOn=false;base.sizzleOn=false;
    const auto raw=renderAdvanced(in,base);
    int failures=0;
    auto test=[&](const char* name,AnvilSettings s,double limit){
        const auto y=renderAdvanced(in,s);
        const double d=diff(y,raw);
        std::printf("%-19s absolute diff %.6f  %s\n",name,d,d>limit?"PASS":"FAIL");
        if(!(d>limit))++failures;
    };
    for(int mode=0;mode<3;++mode){auto s=base;s.sizzleOn=true;s.sizzleMode=mode;s.sizzleAmount=90;
        s.grit=84;s.air=68;test(mode==0?"SIZZLE GRIT":mode==1?"SIZZLE CRUSH":"SIZZLE EXCITER",s,.001);}
    for(int mode=0;mode<4;++mode){auto s=base;s.boostOn=true;s.boostDb=11;s.boostHz=55;s.boostMode=mode;
        test(mode==0?"BOOST KICK 1":mode==1?"BOOST KICK 2":mode==2?"BOOST SNARE":"BOOST RESONATOR",s,.0005);}
    {auto s=base;s.eqOn=true;s.eqGain={8,-6,5,3};test("4 BAND EQ",s,.0005);}
    {auto s=base;s.filterOn=true;s.hpf=170;s.lpf=3000;s.tiltDb=6;test("HP/LP/TILT",s,.001);}
    {auto s=base;s.multibandOn=true;s.lowBand=-9;s.midBand=5;s.highBand=-4;test("MULTIBAND",s,.001);}
    {auto s=base;s.compOn=true;s.threshold=-30;s.ratio=8;test("DYNAMICS",s,.0005);}
    {auto s=base;s.exciterOn=true;s.grit=80;test("FX EXCITER",s,.001);}
    {auto s=base;s.limitOn=true;test("FX LIMIT",s,.00001);}
    // Width must affect MONO material above the crossover (without widening the sub).
    Engine mono;mono.prepare(fs);Settings settings;
    settings.lowPunch=settings.highPunch=settings.body=settings.tight=settings.boost=settings.sizzle=0;
    settings.clipOn=0;settings.heatMode=0;settings.width=2;mono.setSettings(settings);
    double stereoEnergy=0;
    for(int i=0;i<fs/4;++i){float a=.32f*std::sin(float(6.283185307*900*i/fs));float b=a;
        mono.process(a,b);stereoEnergy+=std::abs(a-b);}
    stereoEnergy/=fs/4;
    std::printf("%-19s side diff %.6f  %s\n","MONO INPUT WIDTH",stereoEnergy,stereoEnergy>.0001?"PASS":"FAIL");
    if(stereoEnergy<=.0001)++failures;
    return failures?1:0;
}
