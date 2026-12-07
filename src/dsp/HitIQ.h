#pragma once
// OCR Audio ANVIL X / HIT IQ Phase 03.
// Analysis-only, allocation-free streaming transient + frequency-band classifier.
// The output is a heuristic label (NOT ML source separation and NOT a MIDI note).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ocr::rupture {
class HitIQ final {
public:
    enum class Kind : uint8_t { kick=0, snare=1, hat=2, other=3 };
    struct Event {
        Kind kind=Kind::other;
        double seconds=0.0;
        float confidence=0.f;       // 0..1, heuristic classification confidence
        float peak=0.f;             // linear amplitude, pre-effects
        float attackMs=0.f;         // estimated onset-to-peak interval
        float interOnsetMs=0.f;    // measured time from previous detected hit
        float decayMs=0.f;          // envelope-time estimate; 0 if not measurable
        std::array<float,3> bands{}; // low / mid / high energy shares, 0..1
    };
    void prepare(double rate) noexcept {
        sampleRate=std::clamp(rate,8000.0,384000.0);
        const auto pole=[&](float hz){return float(1.0-std::exp(-6.283185307179586*double(hz)/sampleRate));};
        aLow=pole(180.f);aMid=pole(2200.f);
        aFast=float(1.0-std::exp(-1.0/(sampleRate*.0022)));
        aSlow=float(1.0-std::exp(-1.0/(sampleRate*.045)));
        gateSamples=uint64_t(sampleRate*.055);
        captureSamples=std::max<uint64_t>(1,uint64_t(sampleRate*.027));
        reset();
    }
    void setSensitivity(float scale) noexcept {sensitivity=std::clamp(scale,.25f,3.f);}
    void reset() noexcept {
        lowState=midState=fast=slow=previousFast=0.f;
        sampleIndex=lastOnset=lastConfirmedOnset=0;
        everTriggered=false;pending=false;onsetNow=false;onsetEnvelope=0.f;
        bandEnergy={0,0,0};peak=0.f;peakIndex=0;tail=0.f;beginIndex=0;
        latest={};
    }
    // Called once per INPUT sample before any compression/saturation/bypass.
    // Returns true for a completed hit analysis, normally ~27ms after onset.
    bool process(float left,float right) noexcept {
        onsetNow=false;
        const uint64_t now=sampleIndex++;
        if(!std::isfinite(left)||!std::isfinite(right))return false;
        const float x=std::clamp(.5f*(left+right),-8.f,8.f);
        lowState+=aLow*(x-lowState);
        midState+=aMid*(x-midState);
        const float lo=lowState, mi=midState-lowState, hi=x-midState;
        const float energy=std::sqrt(lo*lo+mi*mi+hi*hi);
        previousFast=fast;
        fast+=aFast*(energy-fast);
        slow+=aSlow*(energy-slow);
        if(pending){
            bandEnergy[0]+=double(lo)*lo;
            bandEnergy[1]+=double(mi)*mi;
            bandEnergy[2]+=double(hi)*hi;
            tail=fast;
            if(fast>peak){peak=fast;peakIndex=now;}
            if(now-beginIndex>=captureSamples){
                finish();pending=false;
                return true;
            }
            return false;
        }
        // Adaptive novelty with a fixed noise floor; rising edge and refractory
        // avoid duplicate onsets during a kick's decay or a long sustained pad.
        const float novelty=fast-slow;
        const float floor=std::max(.008f,slow*.48f)/sensitivity;
        const bool rising=fast>previousFast;
        if(rising&&novelty>floor&&fast>.015f &&
           (!everTriggered || now-lastOnset>=gateSamples)){
            pending=true;everTriggered=true;lastOnset=beginIndex=now;
            onsetNow=true; onsetEnvelope=fast;
            bandEnergy={0,0,0};peak=fast;tail=fast;peakIndex=now;
        }
        return false;
    }
    const Event& event() const noexcept {return latest;}
    bool onsetTriggered() const noexcept {return onsetNow;}
    float onsetLevel() const noexcept {return onsetEnvelope;}
    double elapsedSeconds() const noexcept {return double(sampleIndex)/sampleRate;}
private:
    void finish() noexcept {
        latest={};
        latest.seconds=double(beginIndex)/sampleRate;
        if(lastConfirmedOnset>0 && beginIndex>=lastConfirmedOnset)
            latest.interOnsetMs=float(1000.0*double(beginIndex-lastConfirmedOnset)/sampleRate);
        lastConfirmedOnset=beginIndex;
        latest.peak=std::min(8.f,peak);
        latest.attackMs=float(1000.0*double(peakIndex-beginIndex)/sampleRate);
        // Decay inference is intentionally conservative for sustained/overlapping hits.
        if(tail>.00001f && peak>tail*1.12f)
            latest.decayMs=std::clamp(float(-27.f/std::log(std::max(.001f,tail/peak))),0.f,1500.f);
        const double total=bandEnergy[0]+bandEnergy[1]+bandEnergy[2];
        if(total<1.e-15){latest.kind=Kind::other;return;}
        for(int i=0;i<3;++i)latest.bands[size_t(i)]=float(bandEnergy[size_t(i)]/total);
        const float l=latest.bands[0],m=latest.bands[1],h=latest.bands[2];
        if(l>.53f){
            latest.kind=Kind::kick;
            latest.confidence=std::clamp(.42f+(l-.53f)*1.13f,.42f,.96f);
        }else if(h>.52f){
            latest.kind=Kind::hat;
            latest.confidence=std::clamp(.42f+(h-.52f)*1.10f,.42f,.96f);
        }else if((m+h)>.49f){
            latest.kind=Kind::snare;
            latest.confidence=std::clamp(.40f+.48f*(m+h),.4f,.86f);
        }else{
            latest.kind=Kind::other;
            latest.confidence=.25f;
        }
        // Reduce confidence when the signal has no prominent event envelope.
        if(peak<.028f)latest.confidence*=.72f;
    }
    double sampleRate=44100.;
    float aLow=.01f,aMid=.2f,aFast=.01f,aSlow=.001f;
    float lowState=0,midState=0,fast=0,slow=0,previousFast=0;
    uint64_t sampleIndex=0,lastOnset=0,lastConfirmedOnset=0,beginIndex=0,peakIndex=0;
    uint64_t gateSamples=0,captureSamples=0;
    bool everTriggered=false,pending=false,onsetNow=false;
    float onsetEnvelope=0.f;
    std::array<double,3> bandEnergy{};
    float peak=0,tail=0,sensitivity=1.f;
    Event latest{};
};
} // namespace ocr::rupture
