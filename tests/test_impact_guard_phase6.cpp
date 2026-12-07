#include "../src/dsp/ImpactGuard.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using ocr::rupture::ImpactGuard;
static constexpr double pi=3.14159265358979323846;
static float signal(int i,double hz,double rate,float a){return a*std::sin(float(2*pi*hz*i/rate));}
int main(){
  ImpactGuard ig; ig.prepare(384000.);
  ImpactGuard::Settings s; s.enabled=false;s.driveDb=18.f;s.ceilingDb=-12.f;
  ig.setSettings(s);
  for(int i=0;i<256;++i){float l=signal(i,600,384000,.6f),r=-l;const float ref=l;ig.process(l,r);assert(l==ref && r==-ref);}
  s.enabled=true;s.peakSafety=true;s.shape=1;s.driveDb=18.f;s.sustainDb=8.f;ig.setSettings(s);ig.reset();
  float maximum=0;
  for(int i=0;i<384000;++i){float l=signal(i,90,384000,.85f),r=l;ig.process(l,r);maximum=std::max(maximum,std::abs(l));assert(std::isfinite(l)&&std::isfinite(r));}
  const float safe=std::pow(10.f,(-12.4f)/20.f);
  assert(maximum<=safe+1e-5f);
  assert(ig.meter().peakOut<=safe+1e-5f);
  assert(ig.meter().reductionDb>.1f);
  std::printf("peak clamp %.6f ceiling %.6f reduction %.2f dB\n",maximum,safe,ig.meter().reductionDb);
  // Distinct shape modes at identical levels and gain.
  float results[3];
  for(int mode=0;mode<3;++mode){ig.reset();s.shape=mode;s.driveDb=6;s.ceilingDb=-1;s.sustainDb=0;ig.setSettings(s);float l=.12f,r=-.12f;for(int j=0;j<1000;++j){l=.12f;r=-.12f;ig.process(l,r);}results[mode]=l;}
  std::printf("shape comparison soft %.6f hard %.6f hybrid %.6f\n",results[0],results[1],results[2]);assert(results[1]>results[2] && results[2]>results[0]);
  // Attack protection should retain more transient-to-sustain contrast, not exceed ceiling.
  auto peakAfterAttack=[&](float protect){ig.reset();s.shape=0;s.driveDb=16;s.sustainDb=4;s.transientProtect=protect;s.ceilingDb=-.1f;ig.setSettings(s);float first=0,tail=0;for(int i=0;i<38400;++i){float x=(i<1920?.25f:.08f)*std::sin(float(2*pi*500*i/384000));float r=x;ig.process(x,r);if(i>300&&i<1400)first=std::max(first,std::abs(x));if(i>25000&&i<35000)tail=std::max(tail,std::abs(x));}return first/(tail+.0001f);};
  const float attackPreserved=peakAfterAttack(1.f),unprotected=peakAfterAttack(0.f);
  std::printf("transient/sustain ratios: protected %.4f unprotected %.4f\n",attackPreserved,unprotected);
  assert(attackPreserved>unprotected*1.1f);
  // Stability and boundedness with extreme and invalid input.
  ig.prepare(352800.);s.driveDb=24;s.ceilingDb=-12;s.shape=2;ig.setSettings(s);
  for(int i=0;i<120000;++i){float l=(i%5==0?std::nanf(""):(i%7==0?300.f:-300.f)),r=(i%3==0?INFINITY:1.f);ig.process(l,r);assert(std::isfinite(l)&&std::isfinite(r));assert(std::abs(l)<=ig.sampleCeiling()+1e-5f);assert(std::abs(r)<=ig.sampleCeiling()+1e-5f);}
  std::puts("Impact Guard Phase 06: PASS");
}
