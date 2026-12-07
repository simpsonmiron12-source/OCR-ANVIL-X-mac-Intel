#pragma once
// OCR Audio / ANVIL X / Phase 05: SUB FORGE.
// Portable, deterministic, real-time-safe low-frequency sidechain interaction.
// Optional external kick bus, internal transient pulse, audible-frequency overlap,
// low-band ducking, mono-safe sub and separate upper-bass harmonic generation.
// Phase correlation is DIAGNOSTIC ONLY; no speculative automatic phase rotation.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ocr::rupture {
class SubForge final {
public:
    enum class KeySource : int { automatic=0, sidechain=1, internal=2 };
    struct Settings {
        bool enabled=false;
        KeySource keySource=KeySource::automatic;
        bool externalAvailable=false;
        bool monoSub=true;
        float focusHz=125.f;          // main + key analysis crossover
        float thresholdDb=-28.f;     // sidechain level above which ducking starts
        float duckDb=6.f;            // max reduction of the selected low-frequency region
        float attackMs=2.f;
        float releaseMs=140.f;
        float overlap=1.f;           // 0 bypasses overlap ducking; 1 full
        float harmonics=0.f;         // 0..1, upper-harmonic presence
        float harmonicColor=.5f;     // 0..1: warmer to more textured
    };
    struct Meter {
        float reductionDb=0.f, keyDb=-90.f, mainBassDb=-90.f;
        float overlap=0.f, phaseCorrelation=0.f, harmonicLevel=0.f;
        bool externalUsed=false, externalAvailable=false;
    };

    void prepare(double sampleRate) noexcept {
        rate=std::clamp(sampleRate,8000.0,384000.0);
        for(auto& path:mainLow)path={};
        keyLow={}; keyEnv=ownEnv=0.f;
        duckGain=1.f;wet=0.f;monoBlend=0.f;
        lowPole=targetPole=coefficient(settings.focusHz);
        pulseLeft=0;
        phaseXY=phaseXX=phaseYY=0.f;
        harmFilters={}; harmonicMeter=0.f;
        phaseAlpha=coefficient(180.f);
        smoothing=coefficient(30.f);
        wetSmooth=coefficient(9.f);
        setSettings(settings);
    }
    void setSettings(Settings next) noexcept {
        next.focusHz=bounded(next.focusHz,45.f,300.f,125.f);
        next.thresholdDb=bounded(next.thresholdDb,-54.f,0.f,-28.f);
        next.duckDb=bounded(next.duckDb,0.f,18.f,6.f);
        next.attackMs=bounded(next.attackMs,.2f,50.f,2.f);
        next.releaseMs=bounded(next.releaseMs,20.f,600.f,140.f);
        next.overlap=bounded(next.overlap,0.f,1.f,1.f);
        next.harmonics=bounded(next.harmonics,0.f,1.f,0.f);
        next.harmonicColor=bounded(next.harmonicColor,0.f,1.f,.5f);
        if(static_cast<int>(next.keySource)<0||static_cast<int>(next.keySource)>2)
            next.keySource=KeySource::automatic;
        settings=next;
        targetPole=coefficient(next.focusHz);
        attackAlpha=timePole(next.attackMs);
        releaseAlpha=timePole(next.releaseMs);
        thresholdLinear=gain(next.thresholdDb);
        minimumGain=gain(-next.duckDb);
        // Intentionally filter the generated harmonics above the bass fundamental.
        harmonicHighpass=coefficient(85.f+70.f*next.harmonicColor);
        envelopeFast=timePole(3.f);envelopeSlow=timePole(35.f);
    }
    // The key signals are the host sidechain inputs when externalAvailable=true.
    // internalOnset is an event from HIT IQ's input analysis, not source separation.
    void process(float& left,float& right,float keyL=0.f,float keyR=0.f,
                 bool internalOnset=false) noexcept {
        left=finite(left);right=finite(right);
        const float dryL=left,dryR=right;
        lowPole+=smoothing*(targetPole-lowPole);
        for(auto& path:mainLow)path.setPole(lowPole);
        keyLow.setPole(lowPole);
        const float bassL=mainLow[0].tick(left);
        const float bassR=mainLow[1].tick(right);
        const float bassMid=.5f*(bassL+bassR);
        const float mainDetector=std::max(std::abs(bassL),std::abs(bassR));
        ownEnv+=((mainDetector>ownEnv)?envelopeFast:envelopeSlow)*(mainDetector-ownEnv);
        const bool usingExternal=(settings.keySource==KeySource::sidechain ||
                (settings.keySource==KeySource::automatic&&settings.externalAvailable));
        const bool hasKey=usingExternal?settings.externalAvailable:true;
        float keyBass=0.f;
        if(usingExternal){
            keyBass=keyLow.tick(.5f*(finite(keyL)+finite(keyR)));
        } else {
            // Keep filtering the unused key branch deterministic across changes.
            keyLow.tick(0.f);
            if(internalOnset) pulseLeft=static_cast<uint32_t>(std::max(1.0,rate*.032));
            if(pulseLeft>0){--pulseLeft;keyBass=.65f;}
        }
        if(settings.keySource==KeySource::sidechain && !settings.externalAvailable){
            keyBass=0.f;pulseLeft=0;
        }
        const float keyDetector=std::abs(keyBass);
        keyEnv+=((keyDetector>keyEnv)?envelopeFast:envelopeSlow)*(keyDetector-keyEnv);
        // Work in LINEAR amplitude here: no log10/pow calls per sample.
        // 12 dB above threshold is full key strength (linear ratio ~3.981).
        // Duck only if the key and main audio BOTH have bass energy.
        const float keyActive=hasKey?std::clamp(
            (keyEnv-thresholdLinear)/(thresholdLinear*2.981f+1.e-9f),0.f,1.f):0.f;
        const float ownsBass=std::clamp((ownEnv-.001585f)/.03004f,0.f,1.f);
        const float overlap=keyActive*ownsBass*settings.overlap;
        const float duckTarget=1.f-(1.f-minimumGain)*overlap;
        const float follow=duckTarget<duckGain?attackAlpha:releaseAlpha;
        duckGain+=follow*(duckTarget-duckGain);
        const bool processing=settings.enabled;
        wet+=wetSmooth*((processing?1.f:0.f)-wet);
        const float lowGain=1.f+(duckGain-1.f)*wet;
        monoBlend+=wetSmooth*(((processing&&settings.monoSub)?1.f:0.f)-monoBlend);
        const float monoFactor=monoBlend;
        const float selectedL=bassL+(bassMid-bassL)*monoFactor;
        const float selectedR=bassR+(bassMid-bassR)*monoFactor;
        // High residual = raw input - band-limited bass, guaranteeing exact
        // unity reconstruction at 0% duck / 0% mono regardless of filter phase.
        float outL=dryL-bassL+selectedL*lowGain;
        float outR=dryR-bassR+selectedR*lowGain;
        // Separate upper harmonics, high-passed to avoid amplifying sub DC or
        // destabilizing the fundamental; drive is opt-in and smoothly blended.
        const float mix=settings.harmonics*wet;
        const float drive=2.f+settings.harmonicColor*5.f;
        const float asym=.14f+.26f*settings.harmonicColor;
        float lH=0.f,rH=0.f;
        if(mix>1.e-6f){
            lH=harmonicsFor(selectedL,0,drive,asym);
            rH=harmonicsFor(selectedR,1,drive,asym);
            outL+=mix*lH;outR+=mix*rH;
        }
        harmonicMeter+=.001f*(.5f*(std::abs(mix*lH)+std::abs(mix*rH))-harmonicMeter);
        left=finite(outL);right=finite(outR);
        // Normalized bass/key correlation: advisory, not a promised alignment
        // metric for unrelated musical notes or phase rotation control.
        if(usingExternal && settings.externalAvailable){
            phaseXY+=phaseAlpha*(bassMid*keyBass-phaseXY);
            phaseXX+=phaseAlpha*(bassMid*bassMid-phaseXX);
            phaseYY+=phaseAlpha*(keyBass*keyBass-phaseYY);
        } else {
            phaseXY*=1.f-phaseAlpha;phaseXX*=1.f-phaseAlpha;phaseYY*=1.f-phaseAlpha;
        }
        lastExternal=usingExternal&&settings.externalAvailable;
        lastOverlap=overlap;
    }
    Meter meter() const noexcept {
        Meter m;
        m.reductionDb=std::clamp(-level(std::max(1.e-6f,1.f+(duckGain-1.f)*wet)),0.f,24.f);
        m.keyDb=level(keyEnv);m.mainBassDb=level(ownEnv);
        m.overlap=lastOverlap;
        m.phaseCorrelation=(phaseXX>1.e-8f&&phaseYY>1.e-8f)
            ?std::clamp(phaseXY/std::sqrt(phaseXX*phaseYY),-1.f,1.f):0.f;
        m.harmonicLevel=harmonicMeter;
        m.externalUsed=lastExternal;m.externalAvailable=settings.externalAvailable;
        return m;
    }
    const Settings& getSettings() const noexcept {return settings;}
private:
    struct OnePole {
        float a=.01f,x1=0.f,x2=0.f;
        void setPole(float p) noexcept {a=p;}
        float tick(float in) noexcept {
            x1+=a*(in-x1);x2+=a*(x1-x2);return x1;
        }
    };
    struct HarmonicFilter {float state=0.f;};
    static float bounded(float x,float low,float high,float fallback) noexcept {
        return std::clamp(std::isfinite(x)?x:fallback,low,high);
    }
    static float finite(float x) noexcept {return std::isfinite(x)?std::clamp(x,-16.f,16.f):0.f;}
    static float gain(float db) noexcept {return std::pow(10.f,db*.05f);}
    static float level(float x) noexcept {return 20.f*std::log10(std::max(1.e-9f,x));}
    float coefficient(float hz) const noexcept {
        return float(1.-std::exp(-6.283185307179586*double(hz)/rate));
    }
    float timePole(float ms) const noexcept {
        return float(1.-std::exp(-1000./(rate*double(ms))));
    }
    float harmonicsFor(float bass,int channel,float drive,float asym) noexcept {
        const float saturated=std::tanh(bass*drive+asym*bass*bass);
        const float residual=saturated/std::tanh(drive)-bass;
        auto& state=harmFilters[static_cast<size_t>(channel)].state;
        state+=harmonicHighpass*(residual-state);
        return finite((residual-state)*.86f);
    }
    double rate=48000.;
    Settings settings{};
    std::array<OnePole,2> mainLow{};
    OnePole keyLow{};
    std::array<HarmonicFilter,2> harmFilters{};
    float lowPole=.01f,targetPole=.01f,attackAlpha=.01f,releaseAlpha=.001f;
    float thresholdLinear=.04f,minimumGain=.5f;
    float envelopeFast=.01f,envelopeSlow=.001f;
    float smoothing=.002f,wetSmooth=.001f,phaseAlpha=.001f,harmonicHighpass=.01f;
    float keyEnv=0,ownEnv=0,duckGain=1.f,wet=0.f,monoBlend=0.f;
    float lastOverlap=0.f,harmonicMeter=0.f;
    float phaseXY=0.f,phaseXX=0.f,phaseYY=0.f;
    uint32_t pulseLeft=0;
    bool lastExternal=false;
};
} // namespace ocr::rupture
