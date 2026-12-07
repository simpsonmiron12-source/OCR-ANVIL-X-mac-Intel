// Phase 08.2: Demonstrate audible harmonics on a sine-like 808 without replacing
// its deep fundamental. Checks silence, bypass and GRIT/CRUSH/EXCITER separation.
#include "../src/dsp/AnvilModules.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
using namespace ocr::rupture;
struct Stats {double fundamental=0, residual=0, rms=0;};
static Stats measure(AnvilSettings s,int /*style*/,double baseHz=50.,double hostRate=48000.){
    const double fs=hostRate*8.0;
    AnvilModules stage;stage.prepare(fs);stage.setSettings(s);
    const int n=int(fs*.50), skip=int(fs*.20);
    double ss=0,sc=0,y2=0;
    for(int i=0;i<n;++i){
        const double angle=6.283185307179586*baseHz*double(i)/fs;
        const float x=.22f*float(std::sin(angle));
        float l=x,r=x;stage.pre(l,r);
        assert(std::isfinite(l) && std::isfinite(r));
        assert(std::abs(l-r)<1.e-6f); // preserve mono, including TRUNK rattle
        if(i>=skip){ss+=l*std::sin(angle);sc+=l*std::cos(angle);y2+=l*l;}
    }
    const double count=n-skip;
    const double amp=2*std::hypot(ss,sc)/count;
    const double rms=std::sqrt(y2/count);
    return {amp,std::sqrt(std::max(0.,rms*rms-amp*amp*.5)),rms};
}
static double characterDifference(AnvilSettings a,AnvilSettings b){
    constexpr double fs=384000., hz=50.;
    AnvilModules clean,trunk;
    clean.prepare(fs);trunk.prepare(fs);
    clean.setSettings(a);trunk.setSettings(b);
    double difference=0.;int measured=0;
    for(int i=0;i<int(fs*.45);++i){
        const float x=.22f*float(std::sin(6.283185307179586*hz*i/fs));
        float aL=x,aR=x,bL=x,bR=x;
        clean.pre(aL,aR);trunk.pre(bL,bR);
        if(i>=int(fs*.15)){difference+=std::abs(aL-bL);++measured;}
    }
    return difference/double(measured);
}
int main(){
    AnvilSettings off;off.boostOn=false;off.sizzleOn=false;
    const auto dry=measure(off,0);
    assert(std::abs(dry.fundamental-.22)<.003 && dry.residual<.001);
    AnvilSettings grit=off;
    grit.parallelSizzle=false;grit.sizzleOn=true;grit.sizzleAmount=88.f;grit.grit=80.f;grit.air=67.f;
    grit.gritTexture=65;grit.gritSubProtect=180;grit.gritRattle=73;
    grit.gritLevelMatch=true;grit.sizzleMode=0;
    grit.gritStyle=0;
    const auto clean=measure(grit,0);
    auto cleanSettings=grit;
    grit.gritStyle=1;
    const auto trunk=measure(grit,1);
    std::printf("DRY:   F0 %.5f harmonics %.5f RMS %.5f\n",dry.fundamental,dry.residual,dry.rms);
    std::printf("CLEAN: F0 %.5f harmonics %.5f RMS %.5f\n",clean.fundamental,clean.residual,clean.rms);
    std::printf("TRUNK: F0 %.5f harmonics %.5f RMS %.5f\n",trunk.fundamental,trunk.residual,trunk.rms);
    assert(clean.residual>dry.residual+.012); // real new harmonics on a dark 808
    assert(trunk.residual>dry.residual+.021); // stronger aggressive trunk texture
    // With RMS matching ON, the added energy can match while the timbral
    // waveform remains demonstrably different between Clean and Trunk.
    assert(characterDifference(cleanSettings,grit)>.016);
    assert(clean.rms < dry.rms*1.24);
    assert(trunk.rms < dry.rms*1.24);
    assert(std::abs(clean.fundamental-dry.fundamental)/dry.fundamental<.09);
    assert(std::abs(trunk.fundamental-dry.fundamental)/dry.fundamental<.09);
    // Rattle control must change audio in the selected TRUNK character.
    auto rattling=grit;
    grit.gritRattle=0;
    const auto smoothTrunk=measure(grit,1);
    (void)smoothTrunk;
    assert(characterDifference(rattling,grit)>.005);
    // Disable and zero amount: sample-transparent independent of style.
    grit.sizzleOn=false;assert(std::abs(measure(grit,1).rms-dry.rms)<1.e-6);
    grit.sizzleOn=true;grit.sizzleAmount=0.f;
    assert(std::abs(measure(grit,1).rms-dry.rms)<1.e-6);
    // Stable oversampled operation at 44.1/96k hosts.
    grit.sizzleAmount=80.f;
    assert(std::isfinite(measure(grit,1,50,44100).rms));
    assert(std::isfinite(measure(grit,1,50,96000).rms));
    // CLEAN GRIT is distinct from the two previously supported modes.
    grit.gritStyle=0;
    grit.sizzleMode=1;const auto crush=measure(grit,0);
    grit.sizzleMode=2;const auto exciter=measure(grit,0);
    assert(std::abs(crush.residual-clean.residual)>.001);
    assert(std::abs(exciter.residual-clean.residual)>.001);
    std::puts("ANVIL X Sizzle GRIT CLEAN/TRUNK tests: PASS");
}
