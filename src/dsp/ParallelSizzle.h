#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ocr::rupture {
// Parallel Sizzle engine (v0.17.8). Original DSP modelled on the publicly
// documented behaviour of Cymatics Diablo's Sizzle modes:
//
//  GRIT    - program-dependent filtered noise. A band-limited noise layer whose
//            amplitude follows the input (smooth envelope + rectified waveform),
//            so dull sounds gain "air" without harmonic distortion of the source.
//  CRUSH   - jittered bitcrusher: sample-and-hold with a randomly jittered clock
//            plus bit-depth reduction on the full signal. The crush error is
//            returned in parallel and high-passed so the sub stays clean.
//  EXCITER - multiband harmonic exciter working above ~2 kHz. Three upper bands
//            are saturated independently and only the newly generated harmonics
//            are returned. It excites what is already there (claps, snares, hats)
//            and, like the reference, adds little to a pure sine sub.
//
// process() returns only the wet delta; the host path adds it to the dry signal.
class ParallelSizzle {
public:
    struct Settings {
        int mode=0, character=0;
        float amount=0, drive=18, air=24, texture=45, rattle=40, sub=160;
        bool enabled=true, match=true;
    };
    void prepare(double processingRate,double hostRate) noexcept {
        sr=std::max(8000.,processingRate); host=std::max(8000.,hostRate);
        for(auto& c:ch) c=Channel{};
        seed=0x785a3991u; clock=0;
        dryEnergy=wetEnergy=0; compensation=1; smoothedAmount=0; initial=true;
        noiseScale=float(std::sqrt(sr/48000.));
        attack=coef(.0003); release=coef(.022); slowRelease=coef(.30);
        smooth=coef(.010); matchCoef=coef(.060);
        setSettings(s,true);
    }
    void setSettings(Settings p,bool force=false) noexcept {
        p.mode=std::clamp(p.mode,0,2); p.character=std::clamp(p.character,0,1);
        auto pct=[](float x){return std::isfinite(x)?std::clamp(x,0.f,100.f):0.f;};
        p.amount=pct(p.amount);p.drive=pct(p.drive);p.air=pct(p.air);p.texture=pct(p.texture);p.rattle=pct(p.rattle);
        p.sub=std::isfinite(p.sub)?std::clamp(p.sub,70.f,320.f):160.f;
        const double nyq=std::min(host*.45,20000.);
        if(force||p.air!=s.air||p.sub!=s.sub||p.texture!=s.texture||p.mode!=s.mode||p.drive!=s.drive){
            // GRIT noise band: Texture lowers the bottom edge (fuller), Air raises the top.
            const double gLo=5200.-p.texture*32.;            // 5.2 kHz .. 2.0 kHz
            const double gHi=std::min(nyq,9000.+p.air*110.); // 9 kHz .. 20 kHz
            // CRUSH return: Air opens the top of the crush error.
            const double cHi=std::min(nyq,6000.+p.air*140.);
            for(auto& c:ch){
                c.noiseHP.set(sr,gLo,true); c.noiseLP.set(sr,std::max(gLo*1.3,gHi),false);
                c.crushHP.set(sr,std::max(150.,double(p.sub)),true); c.crushLP.set(sr,cHi,false);
                c.b1HP.set(sr,2000.,true); c.b1LP.set(sr,4500.,false); c.b1Out.set(sr,4500.,true);
                c.b2HP.set(sr,4500.,true); c.b2LP.set(sr,9000.,false); c.b2Out.set(sr,9000.,true);
                c.b3HP.set(sr,9000.,true); c.b3Out.set(sr,9000.,true); c.exLP.set(sr,nyq,false);
                c.finalHP.set(sr,p.mode==2?2000.:(p.mode==0?1000.:std::max(70.,double(p.sub))),true);
            }
        }
        drive=p.drive*.01f; air=p.air*.01f; texture=p.texture*.01f; rattle=p.rattle*.01f;
        // CRUSH clock in processing samples: Drive lowers the hold rate 16 kHz -> 1.8 kHz.
        const double holdHz=std::min(host*.45,16000.*std::pow(1.8/16.,double(drive)));
        holdBase=float(sr/holdHz);
        // CRUSH resolution: Texture removes bits 12 -> 3.
        steps=std::exp2(11.f-8.f*texture);
        const float a=p.enabled?p.amount*.01f:0.f;
        target=a*std::sqrt(a); // gentle start, full at the top like a mix knob
        if(initial||force){smoothedAmount=target;initial=false;}
        if(p.mode!=s.mode){
            for(auto& c:ch){c.held=0;c.crushHP.clear();c.crushLP.clear();c.finalHP.clear();
                c.b1Out.clear();c.b2Out.clear();c.b3Out.clear();c.exLP.clear();}
            clock=0;
        }
        s=p;
    }
    void process(float l,float r,float& dl,float& dr) noexcept {
        dl=dr=0;
        const float in[2]{l,r};
        for(int n=0;n<2;++n){
            auto& c=ch[n]; const float m=std::abs(in[n]);
            c.env+=(m>c.env?attack:release)*(m-c.env);
            c.slow+=(m>c.slow?attack:slowRelease)*(m-c.slow);
        }
        smoothedAmount+=smooth*(target-smoothedAmount);
        // One noise source and one crush clock for both channels: mono in = mono out.
        const float noise=random(seed)*noiseScale;
        bool tick=false;
        if(s.mode==1 && --clock<=0){
            const float jitter=1.f+random(seed)*(.04f+.55f*rattle);
            clock=std::max(1,int(std::lround(holdBase*jitter)));
            tick=true;
        }
        if(target<=0 && smoothedAmount<1.e-5f){smoothedAmount=0;return;}
        float d[2]{};
        for(int n=0;n<2;++n){
            auto& c=ch[n]; const float x=in[n];
            if(s.mode==0){
                // GRIT: noise -> band filter -> amplitude follows the source.
                const float band=c.noiseLP.tick(c.noiseHP.tick(noise));
                const float k=(s.character==1?.55f:.20f)+.40f*drive;  // waveform coupling
                float mod=(1.f-k)*c.env+k*std::abs(x)*1.35f;
                // Transient focus: suppress noise in decaying tails.
                const float ratio=std::clamp(c.env/(c.slow+1.e-6f),0.f,1.f);
                mod*=std::pow(ratio,.25f+2.5f*rattle);
                d[n]=band*mod*(.45f+.6f*drive);
            }else if(s.mode==1){
                // CRUSH: jittered sample-and-hold + bit reduction on the full signal,
                // normalised to the programme peak so quiet hits crunch too.
                if(tick){
                    const float norm=std::max(.004f,c.slow);
                    const float v=std::clamp(x/norm,-1.5f,1.5f);
                    c.held=std::round(v*steps)/steps*norm;
                }
                d[n]=c.crushLP.tick(c.crushHP.tick(c.held-x))*1.25f;
            }else{
                // EXCITER: three upper bands, each saturated independently and added
                // back in parallel (classic exciter: brighter + new harmonics, never
                // subtracts from the source). Saturation is level-normalised per band,
                // so quiet detail is lifted while loud peaks are rounded.
                const float asym=.12f+.62f*texture;               // even-harmonic bias
                const float g=1.4f+drive*5.6f;
                auto excite=[&](float b,float& level){
                    const float m=std::abs(b); level+=(m>level?attack:release)*(m-level);
                    const float norm=std::max(level,.12f*c.env+1.e-5f);
                    return (std::tanh(b/norm*g+asym)-std::tanh(asym))*norm;
                };
                const float b1=c.b1LP.tick(c.b1HP.tick(x));
                const float b2=c.b2LP.tick(c.b2HP.tick(x));
                const float b3=c.b3HP.tick(x);
                // Low band returns mostly what it generates above itself.
                const float s1=excite(b1,c.l1); const float h1=.30f*s1+c.b1Out.tick(s1);
                const float s2=excite(b2,c.l2); const float h2=.45f*s2+c.b2Out.tick(s2);
                const float h3=excite(b3,c.l3);
                d[n]=c.exLP.tick(h1*(.40f+.80f*rattle)+h2*.75f+h3*(.30f+.90f*air))*.55f;
            }
            // Smooth peak bound relative to the programme, then wet-only sub cut.
            const float bound=std::max(1.e-4f,c.env*1.2f);
            d[n]=c.finalHP.tick(bound*std::tanh(d[n]/bound))*smoothedAmount;
        }
        // Level match acts as a ceiling on wet energy relative to the dry input.
        const float dry=.5f*(l*l+r*r), wet=.5f*(d[0]*d[0]+d[1]*d[1]);
        dryEnergy+=matchCoef*(dry-dryEnergy); wetEnergy+=matchCoef*(wet-wetEnergy);
        const float ceiling=s.mode==0?.25f:(s.mode==1?.70f:.40f);
        const float goal=s.match&&wetEnergy>1.e-12f?std::min(1.f,std::sqrt(ceiling*dryEnergy/wetEnergy)):1.f;
        compensation+=matchCoef*(goal-compensation);
        const float gain=s.match?compensation:1.f;
        dl=d[0]*gain; dr=d[1]*gain;
    }
private:
    struct Biquad {
        double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        void clear() noexcept {z1=z2=0;}
        void set(double fs,double f,bool hp) noexcept {
            const double w=6.283185307179586*std::clamp(f,20.,fs*.45)/fs, c=std::cos(w), a=std::sin(w)/1.414213562373095;
            const double k=1./(1.+a);b0=(hp?1.+c:1.-c)*.5*k;b1=(hp?-2.:2.)*b0;b2=b0;a1=-2*c*k;a2=(1.-a)*k;
        }
        float tick(float x) noexcept {double y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return float(y);}
    };
    struct LR4 { Biquad a,b; void clear() noexcept {a.clear();b.clear();} void set(double fs,double f,bool hp) noexcept {a.set(fs,f,hp);b.set(fs,f,hp);} float tick(float x) noexcept{return b.tick(a.tick(x));} };
    struct Channel {
        LR4 noiseHP,noiseLP,crushHP,crushLP,b1HP,b1LP,b1Out,b2HP,b2LP,b2Out,b3HP,b3Out,exLP,finalHP;
        float env=0,slow=0,held=0,l1=0,l2=0,l3=0;
    };
    static float random(uint32_t& x) noexcept {x^=x<<13;x^=x>>17;x^=x<<5;return float(x>>8)*(2.f/16777215.f)-1.f;}
    float coef(double t) const noexcept{return float(1.-std::exp(-1./(sr*t)));}
    Settings s{}; std::array<Channel,2> ch{}; double sr=384000.,host=48000.;
    uint32_t seed=0x785a3991u; int clock=0;
    float dryEnergy=0,wetEnergy=0,compensation=1;
    float attack=.01f,release=.001f,slowRelease=.0001f,smooth=.001f,matchCoef=.001f,noiseScale=1.f;
    float drive=.18f,air=.24f,texture=.45f,rattle=.4f,holdBase=32,steps=64,target=0,smoothedAmount=0; bool initial=true;
};
}
