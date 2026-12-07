#pragma once
// OCR Audio ANVIL X / Phase 04 — independent, real-time safe HIT IQ adapter.
// Transient onset triggers causal, early broadband control; completed HIT IQ
// events (~27ms later) refine the low/mid/high tail depending on classification.
// No lookahead or false promise of separating simultaneous drum instruments.
#include "HitIQ.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ocr::rupture {
class HitIQAdaptive final {
public:
    struct Settings {
        bool enabled=false;                  // phase 03 remains analysis-only unless enabled
        float strength=0.65f;                // 0..1: 0 is bit-transparent
        float reactionMs=80.f;               // gain return / release, 15..250ms
        float confidence=0.35f;              // completed event threshold
        int manualKind=0;                    // 0 auto; 1 kick, 2 snare, 3 hat
    };
    void prepare(double sr) noexcept {
        sampleRate=std::clamp(sr,8000.0,384000.0);
        lowAlpha=poleHz(180.0);
        midAlpha=poleHz(3500.0);
        attackAlpha=poleTime(.0015);
        reset();
    }
    void reset() noexcept {
        lowState={};midState={}; gain={1.f,1.f,1.f}; target={1.f,1.f,1.f};
        hold=0; lastKind=3;acceptedEvents=0;previousEnabled=false;
    }
    void setSettings(Settings s) noexcept {
        s.strength=std::clamp(s.strength,0.f,1.f);
        s.reactionMs=std::clamp(s.reactionMs,15.f,250.f);
        s.confidence=std::clamp(s.confidence,0.f,1.f);
        s.manualKind=std::clamp(s.manualKind,0,3);
        if(previousEnabled && (!s.enabled || s.strength<=0.f)){
            gain={1.f,1.f,1.f};target=gain;hold=0;
        }
        previousEnabled=s.enabled && s.strength>0.f;
        settings=s;
        releaseAlpha=poleTime(double(s.reactionMs)*.001);
    }
    // A HIT IQ onset is detected immediately, long before the final label.
    // This is a restrained transient correction, not delayed attack rewriting.
    void onOnset(float envelope) noexcept {
        if(!active())return;
        const float level=std::clamp(envelope,0.f,1.f);
        const float weak=std::clamp((.20f-level)*4.5f,0.f,1.f);
        const float strong=std::clamp((level-.30f)*2.5f,0.f,1.f);
        const float correction=settings.strength*(.29f*weak-.10f*strong);
        target={1.f+correction,1.f+correction*.80f,1.f+correction*.55f};
        hold=std::max<uint64_t>(hold,uint64_t(sampleRate*.010));
    }
    // The event arrives once its short analysis window has completed.
    // AUTO mode respects the confidence threshold; manual override chooses the
    // response character, not a fictitious source separation of the input.
    void onEvent(const HitIQ::Event& e) noexcept {
        if(!active())return;
        if(settings.manualKind==0 && (e.confidence<settings.confidence || e.kind==HitIQ::Kind::other))return;
        const int type=settings.manualKind?settings.manualKind-1:static_cast<int>(e.kind);
        const float intensity=std::clamp(e.peak,0.f,1.f);
        const float weak=std::clamp((.28f-intensity)*3.2f,0.f,1.f);
        const float strong=std::clamp((intensity-.35f)*2.0f,0.f,1.f);
        const float k=settings.strength;
        target={1.f,1.f,1.f};
        switch(type){
          case 0: // kick: low-band body for weak hits; avoid boosting high-level hits
            target[0]+=k*(.42f*weak-.09f*strong);
            target[1]-=k*.025f;
            break;
          case 1: // snare: support mids without indiscriminate low-end boost
            target[1]+=k*(.40f*weak-.075f*strong);
            target[2]+=k*.055f*weak;
            break;
          case 2: // hat: reduce brittle HF while leaving kick's low end alone
            target[2]-=k*(.25f+.20f*strong);
            break;
          default: return;
        }
        lastKind=type;
        ++acceptedEvents;
        hold=std::max<uint64_t>(hold,uint64_t(sampleRate*.014));
    }
    void process(float& left,float& right) noexcept {
        if(!active())return;                 // exact input passthrough if disabled or 0%
        if(hold>0)--hold;
        else target={1.f,1.f,1.f};
        for(size_t i=0;i<3;++i){
            const float alpha=std::abs(target[i]-1.f)>std::abs(gain[i]-1.f)?attackAlpha:releaseAlpha;
            gain[i]+=alpha*(target[i]-gain[i]);
            gain[i]=std::clamp(gain[i],.62f,1.48f);
        }
        float inputs[2]={std::isfinite(left)?std::clamp(left,-16.f,16.f):0.f,
                         std::isfinite(right)?std::clamp(right,-16.f,16.f):0.f};
        float outputs[2];
        for(int ch=0;ch<2;++ch){
            lowState[ch]+=lowAlpha*(inputs[ch]-lowState[ch]);
            midState[ch]+=midAlpha*(inputs[ch]-midState[ch]);
            const float low=lowState[ch],mid=midState[ch]-low,high=inputs[ch]-midState[ch];
            outputs[ch]=low*gain[0]+mid*gain[1]+high*gain[2];
        }
        left=outputs[0];right=outputs[1];
    }
    bool active() const noexcept {return settings.enabled && settings.strength>0.f;}
    std::array<float,3> appliedGain() const noexcept {return gain;}
    int lastClass() const noexcept {return lastKind;}
    uint64_t eventCount() const noexcept {return acceptedEvents;}
private:
    float poleHz(double hz) const noexcept {return float(1.0-std::exp(-6.283185307179586*hz/sampleRate));}
    float poleTime(double t) const noexcept {return float(1.0-std::exp(-1.0/(sampleRate*std::max(t,.00001))));}
    Settings settings{};
    double sampleRate=48000.0;
    float lowAlpha=.01f,midAlpha=.2f,attackAlpha=.01f,releaseAlpha=.0003f;
    std::array<float,2> lowState{},midState{};
    std::array<float,3> gain{1.f,1.f,1.f},target{1.f,1.f,1.f};
    uint64_t hold=0,acceptedEvents=0;
    int lastKind=3;
    bool previousEnabled=false;
};
} // namespace ocr::rupture
