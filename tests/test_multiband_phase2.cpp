#include "../src/dsp/ThreeBandDynamics.h"
#include <cassert>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace ocr::rupture;
constexpr int rate=48000;
struct Frame { float l,r; };
static float rms(const std::vector<Frame>& x, int start=0){
    double acc=0; for(size_t i=static_cast<size_t>(start);i<x.size();++i)acc+=double(x[i].l)*x[i].l;
    return std::sqrt(acc/double(x.size()-static_cast<size_t>(start)));
}
static std::vector<Frame> sine(float hz,float gain,int count=rate){
    std::vector<Frame> x; x.reserve(count);
    for(int i=0;i<count;++i){float v=gain*std::sin(float(6.283185307179586*hz*i/rate));x.push_back({v,v});}
    return x;
}
static std::vector<Frame> run(const std::vector<Frame>& source,ThreeBandDynamics::Settings s){
    ThreeBandDynamics d; d.prepare(rate);d.setSettings(s);
    auto out=source;for(auto& x:out)d.process(x.l,x.r);
    return out;
}
static float diff(const std::vector<Frame>& a,const std::vector<Frame>& b){
    double v=0;for(size_t i=0;i<a.size();++i)v+=std::abs(a[i].l-b[i].l);return float(v/a.size());
}
int main(){
    ThreeBandDynamics::Settings base;
    base.enabled=true;
    for(auto& b:base.bands){b.enabled=false;b.trimDb=0;b.makeupDb=0;}
    auto in=sine(64,.3f), transparent=run(in,base);
    auto completelyOff=base;completelyOff.enabled=false;
    assert(diff(in,run(in,completelyOff))<1.e-8f);
    std::printf("Unity crossover RMS %.6f -> %.6f\n",rms(in,rate/2),rms(transparent,rate/2));
    // LR4 crossover sum is allpass in magnitude, not equal in instantaneous phase.
    assert(std::abs(rms(in,rate/2)-rms(transparent,rate/2))<.004f);
    // Simultaneous splitting, independent comp and transparent inactive bands.
    auto lo=base;lo.bands[0].enabled=true;lo.bands[0].thresholdDb=-38;lo.bands[0].ratio=5;
    auto compressed=run(in,lo);
    std::printf("64 Hz low-band compression RMS %.4f -> %.4f\n",rms(in,rate/2),rms(compressed,rate/2));
    assert(rms(compressed,rate/2)<rms(in,rate/2)*.82f);
    auto high=sine(8200,.3f);auto highOnly=run(high,lo);
    assert(std::abs(rms(high,rate/2)-rms(highOnly,rate/2))<.015f); // No high-hat attenuation
    // High band independently compresses high-frequency content.
    auto hi=base;hi.bands[2].enabled=true;hi.bands[2].thresholdDb=-38;hi.bands[2].ratio=6;
    assert(rms(run(high,hi),rate/2)<rms(high,rate/2)*.82f);
    // Independent downward expansion: quiet material attenuates below threshold.
    auto exp=base;exp.bands[1].enabled=true;exp.bands[1].mode=1;
    exp.bands[1].thresholdDb=-18;exp.bands[1].ratio=2.5f;
    auto mid=sine(800,.025f);assert(rms(run(mid,exp),rate/2)<rms(mid,rate/2)*.8f);
    // Gain trims, mute, solo and crossovers remain functional.
    auto solo=base;solo.solo=1;
    assert(rms(run(high,solo),rate/2)<rms(high,rate/2)*.08f);
    auto trim=base;trim.bands[0].trimDb=6;
    assert(rms(run(in,trim),rate/2)>rms(in,rate/2)*1.65f);
    auto muted=base;muted.bands[1].muted=true;
    assert(rms(run(mid,muted),rate/2)<rms(mid,rate/2)*.45f);
    // Stereo linking: same gain for left/right even if one channel is much louder.
    ThreeBandDynamics linked;linked.prepare(rate);linked.setSettings(lo);
    double ll=0,rr=0;
    for(int i=0;i<rate;++i){float l=.5f*std::sin(float(6.2831853*64*i/rate));float r=l*.25f;
        linked.process(l,r);if(i>rate/2){ll+=double(l)*l;rr+=double(r)*r;}}
    assert(std::abs(std::sqrt(ll/rr)-4.0)<.08);
    // Changing crossover continuously must never produce NaNs/infs.
    ThreeBandDynamics automation;automation.prepare(rate);automation.setSettings(base);
    for(int i=0;i<rate;++i){if(i%128==0){auto s=base;s.crossoverLowHz=80.f+float(i%700);
        s.crossoverHighHz=2300.f+float(i%3000);automation.setSettings(s);}
        float l=.8f*std::sin(float(6.2831853*430*i/rate)),r=l;
        automation.process(l,r);assert(std::isfinite(l)&&std::isfinite(r));}
    std::puts("PHASE 02 MULTIBAND: all tests passed");
}
