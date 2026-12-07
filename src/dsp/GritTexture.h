#pragma once
// OCR Audio ANVIL X v0.17.4 — SIZZLE GRIT: pitch-locked 808 harmonic rasp.
// No pseudo-random source, broadband noise, or independent oscillators.
// Everything audible is derived from the incoming bass waveform; the unmodified
// sub is preserved by summing only high-passed generated texture to the dry path.
// Standalone, allocation-free, real-time-safe and independent of JUCE.
#include <algorithm>
#include <array>
#include <cmath>

namespace ocr::rupture {
class GritTexture {
public:
    struct Settings {
        int style=0;           // 0 CLEAN, 1 TRUNK, 2 reference-guided 808 harmonics
        float grit=18.f;      // legacy DRIVE
        float texture=45.f;   // harmonic edge / buzz density
        float rattle=40.f;    // pitched contact buzz (TRUNK only, NEVER random noise)
        float subProtectHz=160.f;
        float air=24.f;       // harmonic bandwidth / brightness
        bool levelMatch=true;
    };
    void prepare(double rate) noexcept {
        sampleRate=std::max(8000.0,rate);
        bass={};envelope={};reference={};rmsDry=0.f;rmsWet=0.f;compensation=1.f;
        for(auto& channel:protect)for(auto& filter:channel)filter.reset();
        for(auto& channel:tone)for(auto& filter:channel)filter.reset();
        setSettings(settings,true);
    }
    void setSettings(Settings s,bool force=false) noexcept {
        s.style=std::clamp(s.style,0,2);
        if(s.style!=settings.style) reference={};
        s.grit=std::clamp(s.grit,0.f,100.f);
        s.texture=std::clamp(s.texture,0.f,100.f);
        s.rattle=std::clamp(s.rattle,0.f,100.f);
        s.subProtectHz=std::clamp(s.subProtectHz,70.f,320.f);
        s.air=std::clamp(s.air,0.f,100.f);
        if(force || s.subProtectHz!=settings.subProtectHz)
            for(auto& channel:protect)for(auto& f:channel)
                f.setHighpass(sampleRate,s.subProtectHz);
        // Resonating metal / car-panel buzz is concentrated in the lower mids;
        // dual 12 dB/oct low-passes remove the brittle top-end hiss character.
        const float bandwidth=std::clamp(2100.f + s.air*25.f + s.texture*7.f,1800.f,5600.f);
        if(force || s.air!=settings.air || s.texture!=settings.texture)
            for(auto& channel:tone)for(auto& f:channel)
                f.setLowpass(sampleRate,bandwidth);
        bassAlpha=pole(255.f);
        refAlpha=pole(130.f);
        refGateAlpha=pole(22.f);
        const float sr=static_cast<float>(sampleRate);
        envAttack=1.f-std::exp(-1.f/(.0020f*sr));
        envRelease=1.f-std::exp(-1.f/(.072f*sr));
        rmsAlpha=1.f-std::exp(-1.f/(.160f*sr));
        matchAlpha=1.f-std::exp(-1.f/(.055f*sr));
        cleanDrive=5.0f+s.grit*.135f+s.texture*.06f;
        trunkDrive=11.0f+s.grit*.29f+s.texture*.11f;
        rattleMix=s.rattle*.01f;
        textureMix=s.texture*.01f;
        settings=s;
    }
    float wet(int channel,float input) noexcept {
        channel=std::clamp(channel,0,1);
        input=std::isfinite(input)?std::clamp(input,-8.f,8.f):0.f;
        // Grit is generated from bass waveform, NOT from incoming high-band hiss.
        bass[channel]+=bassAlpha*(input-bass[channel]);
        const float low=bass[channel];
        if(settings.style==2) return referenceWet(channel,input);
        const float energy=std::abs(low);
        auto& env=envelope[channel];
        env+=(energy>env?envAttack:envRelease)*(energy-env);
        float generated=0.f;
        if(settings.style==0) {
            // Warm odd-harmonic rasp; subtract part of the linear component so
            // filtering leaves compact harmonic presence instead of broad gain.
            const float driven=std::tanh(low*cleanDrive);
            generated=.90f*driven+.10f*std::tanh(low*cleanDrive*.46f);
        } else {
            // Pitched waveshaping: harmonic phase and pitch always follow input.
            // The separate rattle texture is a thresholded *portion of the bass
            // wave itself*, so it never creates independent white noise.
            const float clipped=std::clamp(low*trunkDrive,-.92f,.92f);
            const float round=std::tanh(low*trunkDrive*.64f);
            // Envelope normalization tracks a falling 808 without applying
            // a floating buzz after the tail has decayed.
            const float normal=std::clamp(low/(env*1.58f+.0025f),-1.5f,1.5f);
            const float threshold=.48f-.13f*textureMix;
            const float contact=std::copysign(
                std::clamp((std::abs(normal)-threshold)*7.5f,0.f,1.f),normal);
            const float contactBuzz=(1.1f*env)*contact*rattleMix;
            // The fold adds extra harmonic density; unlike randomized noise it
            // repeats with the fundamental and sounds like a vibrating cone.
            const float folded=std::sin(low*trunkDrive*2.15f);
            generated=.53f*clipped+.37f*round
                     +.18f*textureMix*folded
                     +.95f*contactBuzz;
        }
        // Four-pole sub rejection: preserve original 808 fundamental by not
        // replacing or filtering dry bass; add only selected harmonics.
        float above=protect[channel][1].tick(protect[channel][0].tick(generated));
        // Four-pole, non-resonant speaker-tone filter limits gritty upper mids.
        above=tone[channel][1].tick(tone[channel][0].tick(above));
        return .82f*std::tanh(above*1.55f);
    }
    void matchStereo(const float before[2],float after[2]) noexcept {
        if(!settings.levelMatch){compensation=1.f;return;}
        const float dry=.5f*(before[0]*before[0]+before[1]*before[1]);
        const float dl=after[0]-before[0],dr=after[1]-before[1];
        const float wet=.5f*(dl*dl+dr*dr);
        rmsDry+=rmsAlpha*(dry-rmsDry);
        rmsWet+=rmsAlpha*(wet-rmsWet);
        // Limit texture energy without ever attenuating the original bass.
        const float desired=(rmsDry>1.e-7f && rmsWet>1.e-7f)
             ?std::clamp(std::sqrt(.24f*rmsDry/rmsWet),.10f,1.f):1.f;
        compensation+=matchAlpha*(desired-compensation);
        after[0]=before[0]+dl*compensation;
        after[1]=before[1]+dr*compensation;
    }
private:
    // Reference-guided, input-driven harmonic synthesis. Two low-pass poles
    // isolate bass; a validated period estimate converts the waveform and its
    // derivative into quadrature. No free-running oscillator or noise source.
    // H2/H3 are intentionally dominant; H4-H9 are much quieter. The reference
    // is a fully processed recording, not an isolated Diablo transfer function.
    struct RefState {
        double low1=0,low2=0,last=0;
        int elapsed=0, validPeriods=0;
        float hz=40.f, gate=0.f, cyclePeak=0.f, lastPeak=0.f;
        bool seenCrossing=false;
    };
    float referenceWet(int channel,float x) noexcept {
        auto& r=reference[channel];
        const double sr=sampleRate;
        r.low1+=refAlpha*(double(x)-r.low1);
        r.low2+=refAlpha*(r.low1-r.low2);
        const double v=r.low2, prior=r.last;
        r.last=v;
        r.cyclePeak=std::max(r.cyclePeak,float(std::abs(v)));
        r.elapsed=std::min(r.elapsed+1,int(sr*.25));
        if(prior<=0 && v>0) {
            if(r.seenCrossing && r.elapsed>=int(sr/180.) && r.elapsed<=int(sr/20.) && r.cyclePeak>.0005f){
                const float f=float(sr/r.elapsed);
                if(r.validPeriods==0 || std::abs(f-r.hz)<r.hz*.28f) {
                    r.hz=r.validPeriods==0?f:.65f*r.hz+.35f*f;
                    r.validPeriods=std::min(4,r.validPeriods+1);
                } else {r.hz=f;r.validPeriods=1;}
                r.lastPeak=r.cyclePeak;
            } else {r.validPeriods=0;r.lastPeak=0;}
            r.seenCrossing=true;r.elapsed=0;r.cyclePeak=0;
        }
        const bool locked=r.validPeriods>=1 && r.elapsed<int(sr*1.65/r.hz) && r.lastPeak>.0005f;
        r.gate+=refGateAlpha*((locked?1.f:0.f)-r.gate);
        // Compensate the two-pole bass filter approximately, so H2/H3 follow
        // dry waveform phase rather than the phase lag of the analysis filter.
        const double q=-(v-prior)*sr/(6.283185307179586*r.hz);
        const double k=r.hz/130.0;
        const double cr=1.0-k*k, ci=2.0*k;
        const double re=v*cr-q*ci, im=q*cr+v*ci;
        const double mag=std::sqrt(re*re+im*im);
        if(mag<1.e-8 || r.gate<1.e-5f) return 0.f;
        const double u=re/mag, w=im/mag;
        const float amplitude=float(std::min(mag, double(r.lastPeak)*(1+k*k)*1.35));
        const float drive=settings.grit*.01f;
        const float texture=settings.texture*.01f;
        const float rattle=settings.rattle*.01f;
        const float air=settings.air*.01f;
        // A gentle harmonic-frequency weighting honors SUB CUT without
        // eliminating the reference's important 66 and 98 Hz components.
        const float cut=settings.subProtectHz;
        auto weight=[&](int n) noexcept {
            const float ratio=cut/(r.hz*float(n));
            return 1.f/(1.f+.22f*ratio*ratio*ratio*ratio);
        };
        double hr=u,hi=w;
        double sum=0;
        for(int h=2;h<=9;++h){
            const double rr=hr*u-hi*w;hi=hr*w+hi*u;hr=rr;
            float amount=0;double c=1,si=0;
            switch(h){
                case 2: amount=(.06f+.16f*rattle)*drive; c=-.8660254;si=-.5;break; // -150 deg
                case 3: amount=( .245f+.30f*texture)*drive;c=-.656059;si=-.754710;break; // -131 deg
                case 4: amount=.028f*texture*drive;c=.5;si=.8660254;break;
                case 5: amount=.026f*air*drive;c=-1;break;
                default: amount=.008f*air*rattle*drive/float(h-5);c=-.5;si=.8660254;break;
            }
            sum+=amount*weight(h)*(hr*c-hi*si);
        }
        return amplitude*r.gate*float(sum);
    }
    struct Biquad {
        double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        void reset() noexcept {z1=z2=0;}
        void set(double rate,double hz,bool highpass) noexcept {
            constexpr double pi=3.14159265358979323846;
            const double w=2*pi*std::clamp(hz,20.,rate*.45)/rate;
            const double c=std::cos(w),sn=std::sin(w);
            const double a=sn/(2*.70710678118),den=1+a;
            if(highpass){b0=(1+c)*.5/den;b1=-(1+c)/den;b2=b0;}
            else{b0=(1-c)*.5/den;b1=(1-c)/den;b2=b0;}
            a1=-2*c/den;a2=(1-a)/den;
        }
        void setHighpass(double rate,double hz) noexcept{set(rate,hz,true);}
        void setLowpass(double rate,double hz) noexcept{set(rate,hz,false);}
        float tick(float x) noexcept {
            const double y=b0*x+z1;
            z1=b1*x-a1*y+z2;z2=b2*x-a2*y;
            return static_cast<float>(y);
        }
    };
    float pole(float hz)const noexcept {
        return 1.f-std::exp(-6.283185307f*hz/static_cast<float>(sampleRate));
    }
    double sampleRate=384000.0;
    Settings settings{};
    std::array<float,2> bass{},envelope{};
    std::array<RefState,2> reference{};
    float refAlpha=.001f,refGateAlpha=.001f;
    std::array<std::array<Biquad,2>,2> protect{},tone{};
    float bassAlpha=.001f,envAttack=.001f,envRelease=.0001f;
    float rmsAlpha=.0001f,matchAlpha=.0001f;
    float cleanDrive=6.f,trunkDrive=16.f,rattleMix=.4f,textureMix=.45f;
    float rmsDry=0.f,rmsWet=0.f,compensation=1.f;
};
} // namespace ocr::rupture
