#include "../src/dsp/HitIQAdaptive.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
using namespace ocr::rupture;
constexpr double pi=3.14159265358979323846264;

float runResponse(int overrideMode,HitIQ::Kind kind,float freq,float confidence,bool enabled=true,float strength=1.f){
    HitIQAdaptive fx;fx.prepare(48000);
    HitIQAdaptive::Settings s;s.enabled=enabled;s.strength=strength;s.reactionMs=80;s.manualKind=overrideMode;s.confidence=.35f;
    fx.setSettings(s);
    HitIQ::Event e;e.kind=kind;e.peak=.25f;e.confidence=confidence;
    fx.onOnset(.25f);
    fx.onEvent(e);
    double sq=0,ref=0;
    // Evaluate stable processed segment after short transient. After ~15ms
    // event gain holds then starts decaying; the filters are now settled.
    for(int i=0;i<4800;++i){
        const float input=.24f*float(std::sin(2*pi*freq*i/48000.));
        float a=input,b=input;
        fx.process(a,b);
        assert(std::isfinite(a)&&std::isfinite(b));
        assert(std::fabs(a)<1.f&&std::fabs(b)<1.f);
        if(i>250&&i<1500){sq+=a*a;ref+=input*input;}
    }
    return float(std::sqrt(sq/ref));
}
int main(){
    // No audio changes at default (disabled), at 0% or with no qualifying hit.
    assert(std::fabs(runResponse(0,HitIQ::Kind::kick,72.f,.9f,false)-1.f)<.000001f);
    assert(std::fabs(runResponse(0,HitIQ::Kind::kick,72.f,.9f,true,0.f)-1.f)<.000001f);
    const auto kick=runResponse(0,HitIQ::Kind::kick,70.f,.85f);
    const auto hat=runResponse(0,HitIQ::Kind::hat,8200.f,.85f);
    const auto snare=runResponse(0,HitIQ::Kind::snare,900.f,.85f);
    const auto manual=runResponse(3,HitIQ::Kind::other,8200.f,.10f);
    std::cout<<"kick70="<<kick<<" hat8k="<<hat<<" snare900="<<snare<<" manualHat8k="<<manual<<"\n";
    assert(kick>1.02f); // weak kick gets added low-frequency weight
    assert(hat<.96f);  // confirmed hi-hat highs are reduced
    assert(snare>1.02f); // weak snare mids are supported
    assert(manual<.96f); // manual override is allowed for low-confidence hits
    // Unconfident AUTO event does not incorrectly trigger hat correction.
    assert(runResponse(0,HitIQ::Kind::hat,8200.f,.15f)>hat+.06f);
    for(double sr:{44100.,48000.,96000.}){
        HitIQ detect;HitIQAdaptive adapt;detect.prepare(sr);adapt.prepare(sr);
        HitIQAdaptive::Settings s; s.enabled=true;s.strength=.8f; adapt.setSettings(s);
        int onsets=0,events=0;
        for(int i=0;i<int(sr*1.1);++i){
            const auto t=double(i)/sr, phase=std::fmod(t,.25);
            const float sig=phase<.1 ? float(.65*std::exp(-phase*37)*std::sin(2*pi*75*phase)):0.f;
            if(detect.process(sig,sig)){
                adapt.onEvent(detect.event());++events;
            }
            if(detect.onsetTriggered()){++onsets;adapt.onOnset(detect.onsetLevel());}
            auto a=sig,b=sig;adapt.process(a,b);
            assert(std::isfinite(a)&&std::isfinite(b));
        }
        assert(events>=3&&onsets>=3&&adapt.eventCount()>=3);
    }
    std::cout<<"Hit IQ Phase04: PASS\n";
}
