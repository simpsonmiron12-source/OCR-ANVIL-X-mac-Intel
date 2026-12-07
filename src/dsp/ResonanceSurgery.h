#pragma once
// OCR AUDIO / ANVIL X / PHASE 07 — RESONANCE SURGERY
// Two stereo-linked, dynamic peaking cuts with bounded, allocation-free spectral analysis.
// AUTO identifies prominent narrow spectral peaks using an overlapping Hann-Goertzel bank;
// TUNED locks the two centers to the user's frequencies. The detector analyzes mixed
// material; it does NOT promise source separation or identification of individual drums.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace ocr::rupture {
class ResonanceSurgery final {
public:
    struct Settings {
        bool enabled=false;
        int mode=0; // 0=AUTO, 1=TUNED
        float amount=65.f; // 0-100 percent
        float sensitivity=55.f; // 0-100; how readily narrow resonances are treated
        float center1=210.f,center2=1080.f;
        float q=5.f;
        float decayMs=260.f; // dynamic recovery time; cut follows ringing
        float attackProtectMs=18.f;
        float preserveBelowHz=45.f;
        float mix=100.f;
    };
    struct Meter { float frequency1=0,frequency2=0,confidence1=0,confidence2=0,reduction1Db=0,reduction2Db=0,energyDb=-100; bool tracking=false; };
    void prepare(double sr) noexcept {
        sampleRate=std::clamp(sr,8000.,384000.);
        for(size_t i=0;i<bins;++i){
            frequencies[i]=55.f*std::pow(8000.f/55.f,float(i)/float(bins-1));
            coefficients[i]=2.f*std::cos(float(twoPi)*frequencies[i]/float(sampleRate));
        }
        reset();
    }
    void reset() noexcept {
        ring.fill(0.f);
        for(size_t i=0;i<window;++i)hann[i]=.5f-.5f*std::cos(float(twoPi)*float(i)/float(window-1));
        pos=0;written=0;hop=0;holdSamples=0;
        smoothGain.fill(0.f);smoothFreq={210.f,1080.f};targets={210.f,1080.f};
        confidence={0.f,0.f};meterState={};
        for(auto& filter:filters)filter.reset();
        for(auto& filter:filters)filter.configure(440.f,5.f,0.f,float(sampleRate));
        updateCounter=0;
    }
    void setSettings(Settings s) noexcept {
        s.mode=std::clamp(s.mode,0,1);
        s.amount=clamp(s.amount,0.f,100.f);
        s.sensitivity=clamp(s.sensitivity,0.f,100.f);
        s.center1=clamp(s.center1,55.f,8000.f);
        s.center2=clamp(s.center2,55.f,8000.f);
        s.q=clamp(s.q,.75f,16.f);
        s.decayMs=clamp(s.decayMs,35.f,1800.f);
        s.attackProtectMs=clamp(s.attackProtectMs,0.f,85.f);
        s.preserveBelowHz=clamp(s.preserveBelowHz,25.f,180.f);
        s.mix=clamp(s.mix,0.f,100.f);
        settings=s;
        recovery=1.f-std::exp(-1.f/(float(sampleRate)*s.decayMs*.001f));
        // Smooth gain and center changes separately to avoid zipper noise.
        rise=1.f-std::exp(-1.f/(float(sampleRate)*.018f));
        freqFollow=1.f-std::exp(-1.f/(float(sampleRate)*.050f));
        onsetRelease=1.f-std::exp(-1.f/(float(sampleRate)*.002f));
        if(s.mode==1){targets[0]=s.center1; targets[1]=s.center2;confidence={1.f,1.f};}
    }
    void process(float& left,float& right,bool onset=false) noexcept {
        if(!settings.enabled)return;
        if(!std::isfinite(left))left=0.f;
        if(!std::isfinite(right))right=0.f;
        const float originalL=left,originalR=right;
        const float mono=.5f*(left+right);
        ring[pos]=clamp(mono,-8.f,8.f);
        pos=(pos+1)%window;
        written=std::min(written+1,window);
        if(onset)holdSamples=static_cast<int>(settings.attackProtectMs*.001f*float(sampleRate));
        if(holdSamples>0)--holdSamples;
        if(++hop>=stride){
            hop=0;
            if(settings.mode==0 && written==window)analyze();
            if(settings.mode==1){targets[0]=settings.center1;targets[1]=settings.center2; confidence={1.f,1.f};}
        }
        const float protect=(holdSamples>0)?0.f:1.f;
        const float intensity=settings.amount*.01f;
        for(size_t i=0;i<2;++i){
            const float allowed=targets[i]>=settings.preserveBelowHz?1.f:0.f;
            const float intended=-18.f*intensity*confidence[i]*allowed*protect;
            const float speed=intended<smoothGain[i]?rise:(holdSamples>0?onsetRelease:recovery);
            smoothGain[i]+=(intended-smoothGain[i])*speed;
            smoothFreq[i]+=(targets[i]-smoothFreq[i])*freqFollow;
        }
        if((updateCounter++&63u)==0u){
            for(size_t i=0;i<2;++i)
                filters[i].configure(smoothFreq[i],settings.q,smoothGain[i],float(sampleRate));
        }
        for(auto& filter:filters)filter.process(left,right);
        const float wet=settings.mix*.01f;
        left=originalL*(1.f-wet)+left*wet;
        right=originalR*(1.f-wet)+right*wet;
        // Meter values represent the requested dB cut at each detector center,
        // not a calibrated broadband gain-reduction measurement.
        meterState.reduction1Db=-smoothGain[0]*wet;
        meterState.reduction2Db=-smoothGain[1]*wet;
        meterState.frequency1=smoothFreq[0];meterState.frequency2=smoothFreq[1];
        meterState.confidence1=confidence[0];meterState.confidence2=confidence[1];
        meterState.tracking=written==window;
    }
    Meter meter() const noexcept{return meterState;}
private:
    static constexpr size_t window=2048,stride=512,bins=56;
    static constexpr double twoPi=6.2831853071795864769;
    static float clamp(float v,float lo,float hi) noexcept {return std::max(lo,std::min(hi,v));}
    struct PeakFilter {
        float b0=1,b1=0,b2=0,a1=0,a2=0;
        std::array<float,2> z1{},z2{};
        void reset() noexcept {z1={};z2={};}
        void configure(float hz,float q,float gainDb,float sr) noexcept {
            const float frequency=clamp(hz,25.f,.46f*sr);
            const float omega=float(twoPi)*frequency/sr;
            const float alpha=std::sin(omega)/(2.f*clamp(q,.75f,16.f));
            const float a=std::pow(10.f,gainDb/40.f);
            const float denom=1.f+alpha/a;
            b0=(1.f+alpha*a)/denom;
            b1=(-2.f*std::cos(omega))/denom;
            b2=(1.f-alpha*a)/denom;
            a1=b1;
            a2=(1.f-alpha/a)/denom;
        }
        void process(float& l,float& r) noexcept {
            float* values[2]={&l,&r};
            for(int i=0;i<2;++i){
                const float x=(*values[i]);
                const float y=b0*x+z1[static_cast<size_t>(i)];
                z1[static_cast<size_t>(i)]=b1*x-a1*y+z2[static_cast<size_t>(i)];
                z2[static_cast<size_t>(i)]=b2*x-a2*y;
                *values[i]=std::isfinite(y)?y:0.f;
            }
        }
    };
    void analyze() noexcept {
        std::array<float,bins> power{};
        float signalEnergy=0.f;
        // Hann window; goertzel evaluates each sub-bin frequency, not only FFT bins.
        // This is intentionally on the audio thread but uses fixed O(window*bins)
        // arithmetic and no allocation/locking; efficiency benchmarking is still required.
        for(size_t j=0;j<window;++j){
            const auto value=ring[(pos+j)%window];
            signalEnergy+=value*value;
        }
        const float rms=std::sqrt(signalEnergy/float(window));
        meterState.energyDb=20.f*std::log10(std::max(rms,1.e-7f));
        if(rms<.0015f){
            if(settings.mode==0){confidence[0]*=.45f;confidence[1]*=.45f;}
            return;
        }
        std::array<float,window> weighted{};
        for(size_t j=0;j<window;++j)weighted[j]=ring[(pos+j)%window]*hann[j];
        for(size_t i=0;i<bins;++i){
            float s0=0,s1=0,s2=0;
            const float coeff=coefficients[i];
            for(size_t j=0;j<window;++j){
                const float sample=weighted[j];
                s0=sample+coeff*s1-s2;
                s2=s1;s1=s0;
            }
            power[i]=std::max(0.f,(s1*s1+s2*s2-coeff*s1*s2));
        }
        struct Candidate {float score=0,confidence=0;size_t idx=0;};
        Candidate best[2];
        const float minContrast=1.50f-(settings.sensitivity*.0090f); // sensitivity affects selection
        for(size_t i=2;i+2<bins;++i){
            if(frequencies[i]<settings.preserveBelowHz)continue;
            const float here=std::sqrt(power[i]);
            const float neighbors=std::sqrt(std::max(1.e-20f,
                .5f*(power[i-2]+power[i+2])));
            const float contrast=here/(neighbors+1.e-6f);
            if(power[i]<power[i-1]||power[i]<power[i+1]||contrast<minContrast)continue;
            const float confidenceValue=clamp((contrast-minContrast)/(.9f+minContrast),0.f,1.f);
            const float score=confidenceValue*std::sqrt(here);
            if(score>best[0].score){best[1]=best[0];best[0]={score,confidenceValue,i};}
            else if(score>best[1].score && (i>best[0].idx+2 || i+2<best[0].idx))
                best[1]={score,confidenceValue,i};
        }
        for(size_t k=0;k<2;++k){
            if(best[k].score>0.f){
                // Stabilize auto detection by retaining previous center unless new
                // evidence clearly exceeds current confidence.
                const auto proposed=frequencies[best[k].idx];
                if(confidence[k]<.2f || std::abs(std::log(proposed/targets[k]))<.34f ||
                   best[k].confidence>confidence[k]*1.20f)targets[k]=proposed;
                confidence[k]=.72f*confidence[k]+.28f*best[k].confidence;
            }else confidence[k]*=.84f;
        }
    }
    double sampleRate=48000.;
    Settings settings{};
    Meter meterState{};
    std::array<float,window> ring{},hann{};
    std::array<float,bins> frequencies{},coefficients{};
    std::array<float,2> targets{210.f,1080.f},smoothFreq{210.f,1080.f},confidence{};
    std::array<float,2> smoothGain{};
    std::array<PeakFilter,2> filters{};
    size_t pos=0,written=0,hop=0;
    int holdSamples=0;
    uint32_t updateCounter=0;
    float recovery=.0001f,rise=.0006f,freqFollow=.0004f,onsetRelease=.01f;
};
} // namespace ocr::rupture
