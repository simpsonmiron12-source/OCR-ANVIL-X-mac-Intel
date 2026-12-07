#pragma once
// Additional original ANVIL X DSP blocks. No JUCE or heap allocation on the audio thread.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "GritTexture.h"
#include "ParallelSizzle.h"

namespace ocr::rupture {
struct AnvilSettings {
    float boostHz=56.f, boostQ=.72f, boostDb=0.f;
    float hpf=20.f, lpf=20000.f, tiltDb=0.f;
    std::array<float, 4> eqGain{0,0,0,0};
    std::array<float, 4> eqFreq{60,250,2500,10000};
    float air=0.f, grit=0.f, sizzleAmount=0.f;
    int gritStyle=0;
    float gritTexture=45.f,gritRattle=40.f,gritSubProtect=160.f;
    bool gritLevelMatch=true;
    bool parallelSizzle=true;
    int sizzleMode=0, boostMode=0; // independently recalled host-automatable characters
    float lowBand=0.f, midBand=0.f, highBand=0.f;
    float threshold=-12.f, ratio=4.f, attackMs=10.f, releaseMs=120.f;
    bool filterOn=false, eqOn=false, multibandOn=false, compOn=false, exciterOn=false, limitOn=false;
    bool boostOn=true, sizzleOn=true;
    int bandSolo=0; // 0 all; 1 low; 2 mid; 3 high
};
class AnvilModules {
public:
    void prepare(double rate,double hostRate=0) noexcept {
        sampleRate=std::max(8000.0,rate);
        for (auto& filter : lowCut) filter.reset();
        for (auto& filter : highCut) filter.reset();
        for (auto& filter : boost) filter.reset();
        for (auto& filter : boxDip) filter.reset();
        for (auto& band : peq) for (auto& filter : band) filter.reset();
        gritEngine.prepare(sampleRate);
        parallel.prepare(sampleRate,hostRate>0?hostRate:sampleRate);
        bassState={0,0}; midState={0,0}; airState={0,0}; tiltState={0,0}; harmonicState={0,0}; harmonicEvenState={0,0}; crushHeld={0,0}; crushCounter={0,0}; envelope=0;gainReductionDb=0;
        setSettings(current, true);
    }
    void setSettings(AnvilSettings next, bool force=false) noexcept {
        next.hpf=std::clamp(next.hpf,20.f,4000.f);
        next.lpf=std::clamp(next.lpf,500.f,20000.f);
        next.boostHz=std::clamp(next.boostHz,25.f,1500.f);
        next.boostQ=std::clamp(next.boostQ,.25f,6.f);
        next.ratio=std::clamp(next.ratio,1.f,20.f);
        next.tiltDb=std::clamp(next.tiltDb,-12.f,12.f);
        next.sizzleAmount=std::clamp(next.sizzleAmount,0.f,100.f);
        next.air=std::clamp(next.air,0.f,100.f);
        next.grit=std::clamp(next.grit,0.f,100.f);
        next.gritStyle=std::clamp(next.gritStyle,0,2);
        next.attackMs=std::clamp(next.attackMs,.5f,200.f);
        next.releaseMs=std::clamp(next.releaseMs,10.f,2000.f);
        if(force || next.hpf!=current.hpf || next.lpf!=current.lpf) {
            for(auto& f:lowCut) f.setHighPass(sampleRate,next.hpf,.70710678);
            for(auto& f:highCut) f.setLowPass(sampleRate,next.lpf,.70710678);
        }
        if(force || next.boostHz!=current.boostHz || next.boostQ!=current.boostQ
              || next.boostDb!=current.boostDb || next.boostMode!=current.boostMode) {
            // Four genuinely different profiles; not merely four menu labels.
            const int mode=std::clamp(next.boostMode,0,3);
            const double hz=mode==2?std::max(110.f,next.boostHz*2.8f):next.boostHz;
            const double q=mode==0?1.12:mode==1?.55:mode==2?1.35:4.8;
            for(auto& f:boost) f.setPeak(sampleRate,hz,q,next.boostDb);
            for(auto& f:boxDip) f.setPeak(sampleRate,std::min(1300.0,hz*4.5),.70,mode==0?-std::abs(next.boostDb)*.30:0.0);
        }
        for(int b=0;b<4;++b)
            if(force || next.eqGain[b]!=current.eqGain[b] || next.eqFreq[b]!=current.eqFreq[b])
                for(auto& f:peq[b]) f.setPeak(sampleRate,next.eqFreq[b],.85f,next.eqGain[b]);
        lowAlpha=pole(150.f);
        midAlpha=pole(4000.f);
        airAlpha=pole(1900.f);
        harmonicAlpha=pole(1550.f);
        tiltAlpha=pole(900.f);
        tiltLowGain=decibels(-next.tiltDb*.5f);
        tiltHighGain=decibels(next.tiltDb*.5f);
        gritDrive=2.2f+next.grit*.095f;
        gritNorm=1.f/std::max(.1f,std::tanh(gritDrive));
        exciterDrive=2.5f+next.grit*.065f;
        gritEngine.setSettings({next.gritStyle,next.grit,next.gritTexture,next.gritRattle,
                                next.gritSubProtect,next.air,next.gritLevelMatch});
        parallel.setSettings({next.sizzleMode,next.gritStyle,next.sizzleAmount,next.grit,next.air,
                              next.gritTexture,next.gritRattle,next.gritSubProtect,
                              next.sizzleOn && next.parallelSizzle && !(next.sizzleMode==0 && next.gritStyle==2),next.gritLevelMatch},force);
        // IMPORTANT: Sizzle is executed in the 8x oversampled path.
        // The old 2-11 sample hold never entered the audible range after downsampling.
        const float holdRate=juceFreeClamp(12500.f-next.grit*100.f,2500.f,12500.f);
        crushPeriod=std::max(1,static_cast<int>(sampleRate/holdRate));
        crushLevels=std::max(10.f,160.f-next.grit*1.45f);
        attackAlpha=1.f-std::exp(-1.0f/(.001f*next.attackMs*float(sampleRate)));
        releaseAlpha=1.f-std::exp(-1.0f/(.001f*next.releaseMs*float(sampleRate)));
        current=next;
    }
    void preTone(float& left,float& right) noexcept {
        float x[2]{std::clamp(finite(left),-12.f,12.f),std::clamp(finite(right),-12.f,12.f)};
        for(int c=0;c<2;++c){
            float& y=x[c];
            if(current.filterOn) {
                y=highCut[c].tick(lowCut[c].tick(y));
                // Gentle complementary low/high balance centred around 900 Hz.
                tiltState[c]+=tiltAlpha*(y-tiltState[c]);
                const float low=tiltState[c], high=y-low;
                y=low*tiltLowGain+high*tiltHighGain;
            }
            if(current.boostOn) { y=boost[c].tick(y); if(current.boostMode==0) y=boxDip[c].tick(y); }
            if(current.eqOn) for(int b=0;b<4;++b) y=peq[b][c].tick(y);
            if(current.multibandOn || current.bandSolo>0) {
                bassState[c]+=lowAlpha*(y-bassState[c]);
                midState[c]+=midAlpha*(y-midState[c]);
                const float lo=bassState[c];
                const float hi=y-midState[c];
                const float mid=midState[c]-bassState[c];
                const float gl=decibels(current.lowBand),gm=decibels(current.midBand),gh=decibels(current.highBand);
                if(current.bandSolo==1) y=lo*gl;
                else if(current.bandSolo==2) y=mid*gm;
                else if(current.bandSolo==3) y=hi*gh;
                else y=lo*gl+mid*gm+hi*gh;
            }
        }
        left=x[0];right=x[1];
    }
    // One authoritative Sizzle branch. Called after Punch/Body, summed after
    // Heat and before Clip by the actual plugin path. Portable pre() uses it too.
    void textureDelta(float left,float right,float& dl,float& dr) noexcept {
        float x[2]{left,right};
        const float gritBefore[2]{left,right};
        float fxDelta[2]{};
        const bool newPath=current.parallelSizzle && !(current.sizzleMode==0 && current.gritStyle==2);
        if(newPath){
            parallel.process(left,right,dl,dr);
            x[0]+=dl;x[1]+=dr;
        }
        for(int c=0;c<2;++c){
            float& y=x[c];
            const float source=gritBefore[c];
            if(current.exciterOn || (!newPath && current.sizzleOn && current.sizzleAmount>0.001f)){
                // Spectral processing is deliberately parallel and high-passed;
                // do not turn the sub energy into a full-band crushed waveform.
                airState[c]+=airAlpha*(source-airState[c]);
                const float upper=source-airState[c];
                const float amount=(!newPath && current.sizzleOn)?std::clamp(current.sizzleAmount*.01f,0.f,1.f):0.f;
                const float brightness=1.f+current.air*.012f;
                // Generate real upper harmonics even on dark kicks and 808s.
                const float driven=std::tanh(source*gritDrive)*gritNorm;
                harmonicState[c]+=harmonicAlpha*(driven-harmonicState[c]);
                const float newHarmonics=driven-harmonicState[c];
                const int character=std::clamp(current.sizzleMode,0,2);
                float delta=0.f;
                if(character==0){ // GRIT: bass-triggered harmonics, optional trunk rattle
                    delta=gritEngine.wet(c,source);
                }else if(character==1){ // CRUSH: audible sample-hold and bit quantization
                    if(++crushCounter[c]>=crushPeriod){
                        crushCounter[c]=0;
                        crushHeld[c]=std::round(upper*crushLevels)/crushLevels;
                    }
                    delta=(crushHeld[c]-upper)*1.18f+(brightness-1.f)*upper*.45f;
                }else{ // EXCITER: asymmetric new harmonics, DC-blocked
                    const float drivenEven=std::tanh((source+.16f)*exciterDrive)-std::tanh(.16f*exciterDrive);
                    harmonicEvenState[c]+=harmonicAlpha*(drivenEven-harmonicEvenState[c]);
                    const float harmonics=drivenEven-harmonicEvenState[c];
                    delta=(brightness-1.f)*upper*.35f+.88f*harmonics;
                }
                y+=amount*delta;
                if(current.exciterOn) fxDelta[c]=.30f*newHarmonics;
            }
        }
        if(!newPath && current.sizzleOn && current.sizzleAmount>0.001f && current.sizzleMode==0)
            gritEngine.matchStereo(gritBefore,x);
        lastSizzlePeak=std::max(std::abs(x[0]-left),std::abs(x[1]-right));
        dl=x[0]-left+fxDelta[0];dr=x[1]-right+fxDelta[1];
    }
    void pre(float& left,float& right) noexcept {
        preTone(left,right);float dl=0,dr=0;textureDelta(left,right,dl,dr);left+=dl;right+=dr;
    }
    void post(float& left,float& right) noexcept {
        if(current.compOn){
            const float detector=std::max(std::abs(left),std::abs(right));
            const float a=detector>envelope?attackAlpha:releaseAlpha;
            envelope+=a*(detector-envelope);
            const float dB=20.f*std::log10(std::max(envelope,1.e-7f));
            const float reduction=dB>current.threshold?(dB-current.threshold)*(1.f-1.f/current.ratio):0.f;
            const float gain=decibels(-reduction);
            gainReductionDb=reduction;
            left*=gain;right*=gain;
        }else gainReductionDb=0.f;
        if(current.limitOn){
            left=std::tanh(left*1.8f)/1.8f;
            right=std::tanh(right*1.8f)/1.8f;
        }
        left=finite(left);right=finite(right);
    }
    float sizzleWetPeak() const noexcept {return lastSizzlePeak;}
    float gainReduction() const noexcept {return gainReductionDb;}
private:
    struct Biquad{
        double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        void reset() noexcept {z1=z2=0;}
        float tick(float input) noexcept {
            const double y=b0*input+z1;
            z1=b1*input-a1*y+z2;
            z2=b2*input-a2*y;
            return static_cast<float>(y);
        }
        void set(double sr,double hz,double q,double dBgain,int type) noexcept {
            constexpr double pi=3.14159265358979323846;
            hz=std::clamp(hz,15.0,sr*.46);
            q=std::clamp(q,.20,10.0);
            const double w=2*pi*hz/sr,cs=std::cos(w),sn=std::sin(w);
            const double alpha=sn/(2*q),A=std::pow(10.0,dBgain/40.0);
            double B0=0,B1=0,B2=0,A0=0,A1=0,A2=0;
            if(type==0) { // high pass
                B0=(1+cs)*.5;B1=-(1+cs);B2=B0;A0=1+alpha;A1=-2*cs;A2=1-alpha;
            } else if(type==1){ // low pass
                B0=(1-cs)*.5;B1=1-cs;B2=B0;A0=1+alpha;A1=-2*cs;A2=1-alpha;
            } else { // peaking bell, constant skirt-gain
                B0=1+alpha*A;B1=-2*cs;B2=1-alpha*A;
                A0=1+alpha/A;A1=-2*cs;A2=1-alpha/A;
            }
            b0=B0/A0;b1=B1/A0;b2=B2/A0;a1=A1/A0;a2=A2/A0;
        }
        void setPeak(double sr,double f,double q,double gain) noexcept {set(sr,f,q,gain,2);}
        void setLowPass(double sr,double f,double q) noexcept {set(sr,f,q,0,1);}
        void setHighPass(double sr,double f,double q) noexcept {set(sr,f,q,0,0);}
    };
    static float juceFreeClamp(float v,float lo,float hi) noexcept {return std::max(lo,std::min(hi,v));}
    static float finite(float x) noexcept {return std::isfinite(x)?x:0.f;}
    static float decibels(float dB) noexcept {return std::pow(10.f,dB/20.f);}
    float pole(float f) const noexcept {return 1.f-std::exp(-6.2831853f*f/float(sampleRate));}
    GritTexture gritEngine{};
    ParallelSizzle parallel{};
    double sampleRate=192000.0;
    std::array<Biquad,2> lowCut{},highCut{},boost{},boxDip{};
    std::array<std::array<Biquad,2>,4> peq{};
    std::array<float,2> bassState{},midState{},airState{},tiltState{},crushHeld{},harmonicState{},harmonicEvenState{};
    std::array<int,2> crushCounter{};
    float lowAlpha=0.01f,midAlpha=.05f,airAlpha=.05f,harmonicAlpha=.05f,tiltAlpha=.05f,attackAlpha=.01f,releaseAlpha=.001f,envelope=0;
    float tiltLowGain=1.f,tiltHighGain=1.f,gritDrive=1.f,gritNorm=1.f,exciterDrive=1.2f,crushLevels=100.f;
    int crushPeriod=2;
    AnvilSettings current{};
    float gainReductionDb=0.f,lastSizzlePeak=0.f;
};
} // namespace ocr::rupture
