#include "../src/dsp/HitIQ.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
using ocr::rupture::HitIQ;
constexpr double pi=3.141592653589793;
struct Results {int count=0,kick=0,snare=0,hat=0,other=0;float highest=0;};
Results run(double sr,int kind){
    HitIQ detector;detector.prepare(sr);
    Results results;
    const int duration=int(sr*1.4);
    for(int i=0;i<duration;++i){
        double t=double(i)/sr,phase=std::fmod(t,.35),v=0.0;
        if(phase<.12){
            const double env=std::exp(-phase*(kind==0?38.0:kind==1?54.0:86.0));
            if(kind==0)v=.72*env*std::sin(2*pi*64*phase);
            if(kind==1)v=.70*env*(.50*std::sin(2*pi*850*phase)+.50*std::sin(2*pi*2200*phase));
            if(kind==2)v=.75*env*std::sin(2*pi*7800*phase);
        }
        if(detector.process(float(v),float(v))){
            auto e=detector.event();
            assert(e.confidence>=0 && e.confidence<=1);
            assert(e.attackMs>=0 && e.attackMs<30);
            assert(e.seconds>=0 && e.seconds<1.5);
            assert(e.bands[0]>=0 && e.bands[1]>=0 && e.bands[2]>=0);
            if(results.count>0)assert(e.interOnsetMs>250.f && e.interOnsetMs<420.f);
            results.count++;
            results.highest=std::max(results.highest,e.confidence);
            if(e.kind==HitIQ::Kind::kick)results.kick++;
            if(e.kind==HitIQ::Kind::snare)results.snare++;
            if(e.kind==HitIQ::Kind::hat)results.hat++;
            if(e.kind==HitIQ::Kind::other)results.other++;
        }
    }
    return results;
}
int main(){
    for(double sr:{44100.,48000.,96000.}){
        auto k=run(sr,0),s=run(sr,1),h=run(sr,2);
        std::cout<<sr<<" kick "<<k.count<<"/"<<k.kick<<" snare "<<s.count<<"/"<<s.snare<<" hat "<<h.count<<"/"<<h.hat<<"\n";
        assert(k.count>=3&&k.count<=5);
        assert(s.count>=3&&s.count<=5);
        assert(h.count>=3&&h.count<=5);
        assert(k.kick>=3);assert(h.hat>=3);
    }
    HitIQ silence;silence.prepare(48000);
    for(int i=0;i<48000;++i)assert(!silence.process(0,0));
    for(int i=0;i<48000;++i)assert(!silence.process(1.e-4f,1.e-4f));
    std::cout<<"Hit IQ Phase03: PASS\n";
}
