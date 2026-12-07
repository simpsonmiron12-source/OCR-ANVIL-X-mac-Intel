#include "../src/dsp/AnvilModules.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace ocr::rupture;
static float render(AnvilSettings settings,double hz=110.0){
    AnvilModules engine;engine.prepare(48000.0*8.0);engine.setSettings(settings);
    double sum=0;constexpr int n=48000;
    for(int i=0;i<n;++i){
        const float x=.15f*std::sin(6.283185307*hz*i/(48000.0*8.0));
        float l=x,r=x;engine.pre(l,r);engine.post(l,r);
        assert(std::isfinite(l)&&std::isfinite(r));sum+=l*l;
    }
    return float(std::sqrt(sum/n));
}
int main(){
    AnvilSettings dry; const auto baseline=render(dry);
    assert(baseline>0.01f);
    auto boosted=dry;boosted.boostDb=8;boosted.boostMode=1;assert(render(boosted)>baseline*1.25f);
    auto muted=dry;muted.hpf=250;muted.filterOn=true;assert(render(muted)<baseline*.4f);
    auto tilted=dry;tilted.filterOn=true;tilted.tiltDb=10.f;
    assert(std::abs(render(tilted,110.0)-render(dry,110.0))>0.001f);
    auto eq=dry;eq.eqOn=true;eq.eqGain={9,0,0,0};eq.eqFreq={110,250,2500,10000};assert(render(eq)>baseline*1.3f);
    auto mb=dry;mb.multibandOn=true;mb.lowBand=-12;assert(render(mb)<baseline*.8f);
    auto comp=dry;comp.compOn=true;comp.threshold=-36;comp.ratio=10;assert(render(comp)<baseline*.9f);
    auto limit=dry;limit.limitOn=true;assert(std::isfinite(render(limit)));
    // Sizzle modes must change the samples themselves; not just the ComboBox text.
    auto sizzle=dry;sizzle.sizzleOn=true;sizzle.sizzleAmount=85.f;
    sizzle.air=65.f;sizzle.grit=77.f;
    sizzle.sizzleMode=0;const auto gritRms=render(sizzle,7000.0);
    sizzle.sizzleMode=1;const auto crushRms=render(sizzle,7000.0);
    sizzle.sizzleMode=2;const auto exciterRms=render(sizzle,7000.0);
    assert(std::abs(gritRms-crushRms)>1.e-4f);
    assert(std::abs(gritRms-exciterRms)>1.e-4f);
    assert(std::abs(crushRms-exciterRms)>1.e-4f);
    // With amount at zero, switching the Sizzle modes must be transparent.
    sizzle.sizzleAmount=0.f;
    for(int mode=0;mode<3;++mode){sizzle.sizzleMode=mode;assert(std::abs(render(sizzle,7000.0)-render(dry,7000.0))<1.e-4f);}
    auto boostShape=dry;boostShape.boostDb=9.f;boostShape.boostHz=60.f;
    boostShape.boostMode=0;const auto kick1=render(boostShape,90.0);
    boostShape.boostMode=1;const auto kick2=render(boostShape,90.0);
    boostShape.boostMode=2;const auto snare=render(boostShape,90.0);
    boostShape.boostMode=3;const auto reso=render(boostShape,90.0);
    assert(std::abs(kick1-kick2)>1.e-4f);
    assert(std::abs(snare-reso)>1.e-4f);
    std::puts("ANVIL X advanced modules & real Sizzle/Boost modes: PASS");
}
