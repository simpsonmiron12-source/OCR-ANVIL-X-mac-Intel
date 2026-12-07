#pragma once
// OCR AUDIO ANVIL X - 3-band stereo-linked dynamics (phase 02).
// Portable, allocation-free sample path; independent per-band compression/
// downward expansion, soft knee, crossover smoothing, solo/mute and GR meters.
// The crossover uses Linkwitz-Riley 4th-order low/high pairs at each
// crossover. The low band passes through a matching high-crossover allpass
// (LP4 + HP4) to keep the 3-way sum flat in magnitude at unity gain.
// This minimum-phase design introduces phase rotation, not added delay.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ocr::rupture {
class ThreeBandDynamics {
public:
    struct Band {
        float thresholdDb=-18.f, ratio=2.f, attackMs=12.f, releaseMs=100.f;
        float kneeDb=6.f, makeupDb=0.f, trimDb=0.f;
        int mode=0; // 0 compression, 1 downward expansion
        bool enabled=true, muted=false;
    };
    struct Settings {
        float crossoverLowHz=150.f, crossoverHighHz=4000.f;
        bool enabled=false;
        int solo=0; // 0 = all; 1/2/3 = the corresponding band
        std::array<Band,3> bands{};
    };
    void prepare(double sr) noexcept {
        rate=std::clamp(sr,8000.0,768000.0);
        for(auto* bank: {&lpLow,&hpLow,&lpHigh,&hpHigh,&apLowLP,&apLowHP})
            for(auto& row:*bank)for(auto& f:row)f.reset();
        detectors={0.f,0.f,0.f}; gains={1.f,1.f,1.f}; reductions={0.f,0.f,0.f};
        currentLow=makeLowPass(rate,settings.crossoverLowHz);
        currentHigh=makeLowPass(rate,settings.crossoverHighHz);
        currentLowHP=makeHighPass(rate,settings.crossoverLowHz);
        currentHighHP=makeHighPass(rate,settings.crossoverHighHz);
        targetLow=currentLow;targetHigh=currentHigh;
        targetLowHP=currentLowHP;targetHighHP=currentHighHP;
        crossoverSmooth=static_cast<float>(1.0-std::exp(-1.0/(rate*.025)));
        gainSmooth=static_cast<float>(1.0-std::exp(-1.0/(rate*.003)));
        bypassSmooth=static_cast<float>(1.0-std::exp(-1.0/(rate*.012)));
        activeMix=(settings.enabled||settings.solo>0)?1.f:0.f;
        setSettings(settings);
    }
    void setSettings(Settings next) noexcept {
        next.crossoverLowHz=clampFinite(next.crossoverLowHz,45.f,800.f,150.f);
        const float nyq=static_cast<float>(rate*.45);
        next.crossoverHighHz=clampFinite(next.crossoverHighHz,
                                std::max(250.f,next.crossoverLowHz*2.f),
                                std::min(14000.f,nyq),4000.f);
        next.solo=std::clamp(next.solo,0,3);
        for(auto& b:next.bands){
            b.thresholdDb=clampFinite(b.thresholdDb,-72.f,0.f,-18.f);
            b.ratio=clampFinite(b.ratio,1.f,20.f,2.f);
            b.attackMs=clampFinite(b.attackMs,.1f,150.f,12.f);
            b.releaseMs=clampFinite(b.releaseMs,5.f,2500.f,100.f);
            b.kneeDb=clampFinite(b.kneeDb,0.f,24.f,6.f);
            b.makeupDb=clampFinite(b.makeupDb,-18.f,18.f,0.f);
            b.trimDb=clampFinite(b.trimDb,-12.f,12.f,0.f);
            b.mode=std::clamp(b.mode,0,1);
        }
        settings=next;
        targetLow=makeLowPass(rate,next.crossoverLowHz);
        targetHigh=makeLowPass(rate,next.crossoverHighHz);
        targetLowHP=makeHighPass(rate,next.crossoverLowHz);
        targetHighHP=makeHighPass(rate,next.crossoverHighHz);
        for(int i=0;i<3;++i){
            const auto& b=next.bands[static_cast<size_t>(i)];
            attack[static_cast<size_t>(i)]=static_cast<float>(1.0-std::exp(-1000.0/(b.attackMs*rate)));
            release[static_cast<size_t>(i)]=static_cast<float>(1.0-std::exp(-1000.0/(b.releaseMs*rate)));
            makeup[static_cast<size_t>(i)]=dbGain(b.makeupDb+b.trimDb);
        }
    }
    void process(float& left,float& right) noexcept {
        left=safe(left);right=safe(right);
        const float dryL=left,dryR=right;
        smoothCoeffs(currentLow,targetLow);
        smoothCoeffs(currentLowHP,targetLowHP);
        smoothCoeffs(currentHigh,targetHigh);
        smoothCoeffs(currentHighHP,targetHighHP);
        std::array<std::array<float,2>,3> bands{};
        for(int c=0;c<2;++c){
            const float x=c==0?left:right;
            const float low=lpLow[c][1].tick(lpLow[c][0].tick(x,currentLow),currentLow);
            const float rest=hpLow[c][1].tick(hpLow[c][0].tick(x,currentLowHP),currentLowHP);
            const float mid=lpHigh[c][1].tick(lpHigh[c][0].tick(rest,currentHigh),currentHigh);
            const float high=hpHigh[c][1].tick(hpHigh[c][0].tick(rest,currentHighHP),currentHighHP);
            // Match the low band's phase to the high crossover applied to
            // mid + high. LP4+HP4 is a unit-magnitude allpass response.
            const float lowAP=apLowLP[c][1].tick(apLowLP[c][0].tick(low,currentHigh),currentHigh)
                            +apLowHP[c][1].tick(apLowHP[c][0].tick(low,currentHighHP),currentHighHP);
            bands[0][c]=lowAP;
            bands[1][c]=mid;
            bands[2][c]=high;
        }
        float outs[2]={0.f,0.f};
        for(int i=0;i<3;++i){
            const auto j=static_cast<size_t>(i);
            const auto& b=settings.bands[j];
            const float detector=std::max(std::abs(bands[j][0]),std::abs(bands[j][1]));
            const float alpha=detector>detectors[j]?attack[j]:release[j];
            detectors[j]+=alpha*(detector-detectors[j]);
            float desiredGain=1.f;
            if(settings.enabled && b.enabled){
                const float level=20.f*std::log10(std::max(detectors[j],1.e-9f));
                const float distance=b.mode==0?level-b.thresholdDb:b.thresholdDb-level;
                const float excess=softKnee(distance,b.kneeDb);
                const float db=std::min(72.f,excess*(b.mode==0?(1.f-1.f/b.ratio):(b.ratio-1.f)));
                reductions[j]=db;
                desiredGain=dbGain(-db);
            }else reductions[j]=0.f;
            gains[j]+=gainSmooth*(desiredGain-gains[j]);
            const float outputGain=(settings.enabled?makeup[j]:1.f)*gains[j];
            const bool audible=(settings.solo==0 || settings.solo==i+1) &&
                               !(settings.enabled && b.muted);
            if(audible){
                outs[0]+=bands[j][0]*outputGain;
                outs[1]+=bands[j][1]*outputGain;
            }
        }
        // An OFF module must produce the untouched input, not the inherent
        // allpass phase of an LR crossover. Crossfade the active DSP on changes.
        const float target=(settings.enabled||settings.solo>0)?1.f:0.f;
        activeMix+=bypassSmooth*(target-activeMix);
        left=safe(dryL*(1.f-activeMix)+outs[0]*activeMix);
        right=safe(dryR*(1.f-activeMix)+outs[1]*activeMix);
    }
    std::array<float,3> gainReductionDb() const noexcept{return reductions;}
    const Settings& getSettings() const noexcept {return settings;}
private:
    struct Coeff{float b0=1,b1=0,b2=0,a1=0,a2=0;};
    struct Filter {
        float z1=0,z2=0;
        void reset() noexcept{z1=z2=0;}
        float tick(float x,const Coeff& c) noexcept{
            const float y=c.b0*x+z1;
            z1=c.b1*x-c.a1*y+z2;
            z2=c.b2*x-c.a2*y;
            if(!std::isfinite(y)||!std::isfinite(z1)||!std::isfinite(z2)) {reset();return 0.f;}
            return y;
        }
    };
    static float safe(float x) noexcept {return std::isfinite(x)?std::clamp(x,-32.f,32.f):0.f;}
    static float clampFinite(float v,float a,float b,float fallback) noexcept {
        return std::clamp(std::isfinite(v)?v:fallback,a,b);
    }
    static float dbGain(float dB) noexcept {return std::pow(10.f,dB*.05f);}
    static Coeff makeLowPass(double sr,float hz) noexcept{
        constexpr double pi=3.14159265358979323846;
        hz=std::clamp(hz,20.f,static_cast<float>(sr*.45));
        const double w=2*pi*double(hz)/sr, c=std::cos(w),s=std::sin(w);
        const double a=s/(2.0*0.7071067811865476);
        const double inv=1.0/(1.0+a);
        return {float((1-c)*.5*inv),float((1-c)*inv),float((1-c)*.5*inv),
                float(-2*c*inv),float((1-a)*inv)};
    }
    static Coeff makeHighPass(double sr,float hz) noexcept{
        constexpr double pi=3.14159265358979323846;
        hz=std::clamp(hz,20.f,static_cast<float>(sr*.45));
        const double w=2*pi*double(hz)/sr, c=std::cos(w),s=std::sin(w);
        const double a=s/(2.0*0.7071067811865476);
        const double inv=1.0/(1.0+a);
        return {float((1+c)*.5*inv),float(-(1+c)*inv),float((1+c)*.5*inv),
                float(-2*c*inv),float((1-a)*inv)};
    }
    void smoothCoeffs(Coeff& a,const Coeff& b) const noexcept{
        a.b0+=crossoverSmooth*(b.b0-a.b0);a.b1+=crossoverSmooth*(b.b1-a.b1);
        a.b2+=crossoverSmooth*(b.b2-a.b2);a.a1+=crossoverSmooth*(b.a1-a.a1);
        a.a2+=crossoverSmooth*(b.a2-a.a2);
    }
    static float softKnee(float distance,float knee) noexcept {
        if(knee<.001f)return std::max(0.f,distance);
        const float half=knee*.5f;
        if(distance<=-half)return 0.f;
        if(distance>=half)return distance;
        const float t=distance+half;
        return t*t/(2.f*knee);
    }
    double rate=48000.0;
    Settings settings{};
    Coeff currentLow{},currentHigh{},currentLowHP{},currentHighHP{};
    Coeff targetLow{},targetHigh{},targetLowHP{},targetHighHP{};
    using FilterBank=std::array<std::array<Filter,2>,2>;
    FilterBank lpLow{},hpLow{},lpHigh{},hpHigh{},apLowLP{},apLowHP{};
    std::array<float,3> detectors{},gains{1.f,1.f,1.f},reductions{},attack{},release{},makeup{};
    float crossoverSmooth=.001f,gainSmooth=.01f,bypassSmooth=.01f,activeMix=0.f;
};
} // namespace ocr::rupture
