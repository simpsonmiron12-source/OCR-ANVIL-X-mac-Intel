// v0.17.8 Sizzle behaviour tests: GRIT = program-dependent filtered noise,
// CRUSH = jittered bitcrusher, EXCITER = multiband harmonics above 2 kHz.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/dsp/ParallelSizzle.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
using namespace ocr::rupture;
constexpr double pi=3.141592653589793;
struct M {double wet=0,leak=0,coherent=0,h2=0,h3=0;};
static ParallelSizzle::Settings base(int mode){ParallelSizzle::Settings p;p.mode=mode;p.amount=100;p.drive=60;p.air=45;p.texture=50;p.rattle=40;p.sub=120;return p;}
static M tone(double host,ParallelSizzle::Settings p,double hz,float amp){
 const double fs=host*8.;ParallelSizzle s;s.prepare(fs,host);s.setSettings(p,true);
 const int period=int(std::round(fs/hz)),skip=int(fs*.15),count=period*int(std::ceil(fs*1.0/period));
 std::vector<double> cyc(period,0.);double w=0,c=0,sn=0,c2=0,s2=0,c3=0,s3=0;const int cycles=count/period;
 for(int i=0;i<skip+count;++i){const double ph=2*pi*double(i%period)/period;float x=amp*float(std::sin(ph)),a,b;s.process(x,x,a,b);
  assert(std::isfinite(a)&&std::abs(a-b)<1e-7f);
  if(i>=skip){w+=a*a;c+=a*std::cos(ph);sn+=a*std::sin(ph);c2+=a*std::cos(2*ph);s2+=a*std::sin(2*ph);c3+=a*std::cos(3*ph);s3+=a*std::sin(3*ph);cyc[(i-skip)%period]+=a/cycles;}}
 double coh=0;for(double v:cyc)coh+=v*v/period;M m;m.wet=std::sqrt(w/count);m.leak=2*std::hypot(c,sn)/count;
 m.coherent=coh/std::max(1e-20,w/count);m.h2=2*std::hypot(c2,s2)/count;m.h3=2*std::hypot(c3,s3)/count;return m;
}
// Decaying 808: returns wet RMS in the attack window and in the late tail.
static void decay(ParallelSizzle::Settings p,double& early,double& late){
 const double host=48000,fs=host*8;ParallelSizzle s;s.prepare(fs,host);s.setSettings(p,true);double e=0,l=0;int ne=0,nl=0;
 for(int i=0;i<int(fs*.8);++i){double t=i/fs;float x=float(.4*std::exp(-4*t)*std::sin(2*pi*45*t)),a,b;s.process(x,x,a,b);
  if(t>.02&&t<.12){e+=a*a/(x*x+1e-9)*0+a*a;++ne;} if(t>.5){l+=a*a;++nl;}}
 early=std::sqrt(e/ne);late=std::sqrt(l/nl);
}
int main(){
 for(double host:{44100.,48000.,96000.}){
  // GRIT on a pure sine 808: audible, NOT harmonic distortion, sub untouched.
  for(double hz:{33.,50.}){auto g=tone(host,base(0),hz,.25f);
   printf("host %.0f GRIT %g Hz wet %.5f coherent %.3f leak %.6f\n",host,hz,g.wet,g.coherent,g.leak);
   assert(g.wet>.01);assert(g.coherent<.08);assert(g.leak<.002);}
  // CRUSH: stepped texture on bass and much more on percussion-band content.
  {auto c=tone(host,base(1),50,.25f),hi=tone(host,base(1),3150,.1f);
   printf("host %.0f CRUSH bass %.5f upper %.5f leak %.6f\n",host,c.wet,hi.wet,c.leak);
   assert(c.wet>.0005);assert(hi.wet>.02);assert(c.leak<.003);}
  // EXCITER: 2nd/3rd harmonics of upper content, essentially nothing on a sine sub.
  {auto e=tone(host,base(2),3150,.1f),sub=tone(host,base(2),50,.25f);
   printf("host %.0f EXCITER upper %.5f h2 %.5f h3 %.5f sub %.7f\n",host,e.wet,e.h2,e.h3,sub.wet);
   assert(e.h2>.001&&e.h3>.001);assert(sub.wet<.0005);}
 }
 // GRIT follows the hit: Rattle (transient focus) suppresses noise in the tail.
 {auto p=base(0);double e0,l0,e1,l1;p.rattle=0;decay(p,e0,l0);p.rattle=100;decay(p,e1,l1);
  printf("GRIT tail/attack rattle0 %.4f rattle100 %.4f\n",l0/e0,l1/e1);assert(l1/e1<l0/e0*.6);}
 // CRUSH jitter actually changes the clock.
 {auto p=base(1);p.rattle=0;auto a=tone(48000,p,3150,.1f);p.rattle=100;auto b=tone(48000,p,3150,.1f);assert(std::abs(a.wet-b.wet)>1e-5||a.coherent!=b.coherent);}
 // Amount 0 / disabled are exactly silent; fresh silence is exactly silent.
 for(int mode=0;mode<3;++mode){auto p=base(mode);p.amount=0;assert(tone(48000,p,50,.25f).wet==0);p.amount=100;p.enabled=false;assert(tone(48000,p,50,.25f).wet==0);
  ParallelSizzle s;s.prepare(384000,48000);s.setSettings(base(mode),true);for(int i=0;i<20000;++i){float a,b;s.process(0,0,a,b);assert(a==0&&b==0);}}
 // Mode switching under signal stays finite and bounded.
 ParallelSizzle s;s.prepare(384000,48000);auto p=base(0);s.setSettings(p,true);
 for(int i=0;i<180000;++i){if(i%12000==0){p.mode=(i/12000)%3;p.drive=float((i/12000)*13%101);s.setSettings(p);}
  float x=.3f*std::sin(float(2*pi*50*i/384000.))+.05f*std::sin(float(2*pi*4100*i/384000.)),a,b;s.process(x,x,a,b);assert(std::isfinite(a)&&std::abs(a)<1.f);}
 puts("Sizzle GRIT noise / CRUSH jitter / EXCITER multiband PASS");
}
