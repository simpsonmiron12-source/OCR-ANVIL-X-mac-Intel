#pragma once
// OCR AUDIO / ANVIL X / PHASE 06 — IMPACT GUARD
// Portable, bounded, stereo-linked, allocation-free nonlinear processing.
// This class is fed by the existing JUCE 8x oversampled processing chain.
// Peak detector can be measured at an effective 2x, 4x, or 8x resolution;
// the nonlinear clipper itself ALWAYS runs at the full 8x signal rate.
// Oversampled sample peaks are an estimate, NOT ITU-R BS.1770 certified
// true-peak measurements of the eventual reconstructed output.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ocr::rupture {
class ImpactGuard final {
public:
    struct Settings {
        bool enabled=false;
        bool peakSafety=true;
        float driveDb=6.f;
        float sustainDb=3.f;
        float ceilingDb=-1.f;
        float transientProtect=0.65f;
        float attackMs=1.5f;
        float releaseMs=100.f;
        int shape=2;             // 0=soft, 1=hard, 2=hybrid
        int detectorRate=2;      // 0=2x, 1=4x, 2=8x, input stream is 8x
    };
    struct Meter {
        float reductionDb=0.f;
        float onset=0.f;
        float peakIn=0.f;
        float peakOut=0.f;
        float gain=1.f;
    };
    void prepare(double oversampledRate) noexcept {
        rate=std::clamp(oversampledRate,16000.,1536000.);
        reset();
    }
    void reset() noexcept {
        fast=slow=0.f; low[0]=low[1]=0.f;
        gr=onset=0.f;
        lastMeter={};
        peakCounter=0;
    }
    void setSettings(Settings next) noexcept {
        next.driveDb=clamp(next.driveDb,0.f,24.f);
        next.sustainDb=clamp(next.sustainDb,0.f,18.f);
        next.ceilingDb=clamp(next.ceilingDb,-12.f,0.f);
        next.transientProtect=clamp(next.transientProtect,0.f,1.f);
        next.attackMs=clamp(next.attackMs,0.1f,30.f);
        next.releaseMs=clamp(next.releaseMs,5.f,600.f);
        next.shape=std::clamp(next.shape,0,2);
        next.detectorRate=std::clamp(next.detectorRate,0,2);
        settings=next;
        // Compute expensive coefficients once per audio block, never per sample.
        fastCoefficient=pole(std::max(.0001f,next.attackMs*.001f));
        slowCoefficient=pole(.038f);
        releaseCoefficient=pole(next.releaseMs*.001f);
        bassCoefficient=1.f-std::exp(-6.28318530718f*145.f/float(rate));
        driveGain=dbGain(next.driveDb);
        sustainGain=dbGain(next.sustainDb);
        // 0.4 dB reconstruction margin when peak safety is engaged.
        ceiling=dbGain(next.ceilingDb-(next.peakSafety?.4f:0.f));
    }
    // Two-channel nonlinear clipping: call once for EVERY 8x sample.
    // The clipper is zero-lookahead; it cannot guarantee retention of a
    // transient above the ceiling. It preserves RELATIVE attack dynamics by
    // reducing drive during attacks, while limiting sample values to ceiling.
    void process(float& l,float& r) noexcept {
        if(!settings.enabled){return;}
        l=sanitize(l);r=sanitize(r);
        const float level=std::max(std::abs(l),std::abs(r));
        const float fa=level>fast?fastCoefficient:releaseCoefficient;
        fast+=fa*(level-fast);
        slow+=slowCoefficient*(level-slow);
        // Shared stereo detector: preserving relative channel balance.
        const float transient=clamp((fast-slow)/(slow+.045f),0.f,1.5f)/1.5f;
        onset+=.08f*(transient-onset);
        const float dynamicDrive=1.f+((driveGain-1.f)*(1.f-.08f*settings.transientProtect*onset));
        // Sustain lift is deliberately diminished during transients.
        const float dynamicSustain=(1.f+(sustainGain-1.f)*(1.f-onset))
             * (1.f-.72f*settings.transientProtect*(1.f-onset));
        const float gain=dynamicDrive*dynamicSustain;
        const float safety=std::max(.00001f,ceiling);
        const float oldPeak=level;
        float* channels[2]={&l,&r};
        for(int c=0;c<2;++c){
            float& x=*channels[c];
            low[c]+=bassCoefficient*(x-low[c]);
            // Keep sub content from generating spurious clipping artifacts.
            const float lowPart=low[c], upper=x-lowPart;
            const float input=lowPart*(1.f+(gain-1.f)*.45f)+upper*gain;
            const float hard=clamp(input,-safety,safety);
            const float soft=safety*std::tanh(input/std::max(.0001f,safety));
            const float hybrid=0.5f*(hard+soft);
            x=settings.shape==0?soft:settings.shape==1?hard:hybrid;
            x=clamp(sanitize(x),-safety,safety);
        }
        const float resultPeak=std::max(std::abs(l),std::abs(r));
        const float clippedPeak=oldPeak*gain;
        const float sampleGr=clamp(20.f*std::log10(std::max(1.f,clippedPeak/std::max(.00001f,resultPeak))),0.f,60.f);
        gr+=.002f*(sampleGr-gr);
        // Decimate PEAK READOUT only. Processing always runs at 8x.
        const uint32_t stride=settings.detectorRate==0?4u:settings.detectorRate==1?2u:1u;
        if((peakCounter++%stride)==0u){
            lastMeter.peakIn=std::max(oldPeak,lastMeter.peakIn*.9995f);
            lastMeter.peakOut=std::max(resultPeak,lastMeter.peakOut*.9995f);
        }
        lastMeter.reductionDb=gr;
        lastMeter.onset=onset;
        lastMeter.gain=gain;
    }
    Meter meter() const noexcept { return lastMeter; }
    float sampleCeiling() const noexcept {return ceiling;}
private:
    static float clamp(float x,float lo,float hi) noexcept {return std::max(lo,std::min(hi,x));}
    static float sanitize(float x) noexcept {return std::isfinite(x)?clamp(x,-32.f,32.f):0.f;}
    static float dbGain(float dB) noexcept{return std::pow(10.f,dB*.05f);}
    float pole(float seconds) const noexcept {return 1.f-std::exp(-1.f/std::max(1.f,float(rate)*seconds));}
    Settings settings{};
    Meter lastMeter{};
    double rate=384000.;
    float fast=0,slow=0,gr=0,onset=0;
    float low[2]{};
    float fastCoefficient=.01f,slowCoefficient=.001f,releaseCoefficient=.0002f,bassCoefficient=.01f;
    float driveGain=1.f,sustainGain=1.f,ceiling=.891f;
    uint32_t peakCounter=0;
};
} // namespace ocr::rupture
