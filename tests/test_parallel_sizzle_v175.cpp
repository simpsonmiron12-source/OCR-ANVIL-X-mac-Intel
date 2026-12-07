// Assertions remain active even in Release builds.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/dsp/AnvilModules.h"
#include "../src/dsp/RuptureEngine.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <array>
#include <vector>
using namespace ocr::rupture;
constexpr double pi=3.141592653589793;
struct Result {double delta=0,fundamental=0,leak=0,third=0,second=0,tail=0,peak=0;};
static Result run(double host,int mode,float amount,bool enabled=true,int heat=0,bool clip=false,bool bassOnly=false){
 double rate=host*8.;
 AnvilModules a;a.prepare(rate,host);AnvilSettings s;s.boostOn=false;s.sizzleOn=enabled;s.sizzleMode=mode;s.sizzleAmount=amount;s.grit=80;s.air=55;s.gritTexture=65;s.gritRattle=75;s.parallelSizzle=true;s.gritLevelMatch=true;a.setSettings(s,true);
 Engine e,dry;e.prepare(rate);dry.prepare(rate);Settings es;es.lowPunch=es.highPunch=es.body=es.tight=es.boost=es.sizzle=0;es.heatMode=heat;es.heatDb=15;es.clipOn=clip?1:0;es.ceilingDb=-2;es.width=1;es.subLock=0;e.setSettings(es);dry.setSettings(es);
 double wet2=0,cs=0,sn=0,lc=0,ls=0,h3c=0,h3s=0,h2c=0,h2s=0;int count=0;Result res;
 for(int i=0;i<int(rate*.76);++i){double t=i/rate;const float x=t<.45f?float(.24*std::sin(2*pi*50*t)+(bassOnly?0:.035*std::sin(2*pi*3150*t))):0.f;
    float l=x,r=x,bl=x,br=x,dl=0,dr=0;a.preTone(l,r);e.processWithParallel(l,r,[&](float aa,float bb,float& outL,float& outR){a.textureDelta(aa,bb,outL,outR);dl=outL;dr=outR;});a.post(l,r);dry.process(bl,br);
    assert(std::isfinite(l)&&std::isfinite(r));assert(std::abs(l-r)<1.e-6f);assert(std::abs(dl-dr)<1.e-6f);
    if(t>.20&&t<.44){const double phase=2*pi*50*t;const double d=l-bl;wet2+=d*d;cs+=l*std::cos(phase);sn+=l*std::sin(phase);lc+=d*std::cos(phase);ls+=d*std::sin(phase);h3c+=d*std::cos(2*pi*9450*t);h3s+=d*std::sin(2*pi*9450*t);h2c+=d*std::cos(2*pi*6300*t);h2s+=d*std::sin(2*pi*6300*t);++count;}
    if(t>.70)res.tail=std::max(res.tail,double(std::abs(dl)));
    if(t>.2)res.peak=std::max(res.peak,double(std::abs(l)));
 }
 res.delta=std::sqrt(wet2/count);res.fundamental=2*std::hypot(cs,sn)/count;res.leak=2*std::hypot(lc,ls)/count;res.third=2*std::hypot(h3c,h3s)/count;res.second=2*std::hypot(h2c,h2s)/count;return res;
}
int main(){
 for(double host:{44100.,48000.,96000.}){
  for(int mode=0;mode<3;++mode){
   auto off=run(host,mode,0),disabled=run(host,mode,100,false),mid=run(host,mode,50),full=run(host,mode,100);
   printf("host %.0f mode %d wet difference RMS %.5f partial %.5f sub leak %.6f tail %.6f\n",host,mode,full.delta,mid.delta,full.leak,full.tail);
   assert(off.delta<1e-7&&disabled.delta<1e-7);assert(full.delta>.005);assert(mid.delta>.001&&full.delta>mid.delta*1.12);assert(full.leak<.003);assert(full.tail<.001);
   assert(std::abs(full.fundamental-.24)<.004);
   if(mode==2){assert(full.second>.001&&full.third>.001);}
  }
  auto bass=run(host,0,100,true,0,false,true);assert(bass.delta>.008);assert(bass.leak<.003);assert(bass.tail<.001);
 }
 // Integrated post-Heat mixing: with clip and compressor off, the Sizzle delta
 // must remain essentially identical regardless of upstream Heat mode.
 for(int mode=0;mode<3;++mode){auto noHeat=run(48000,mode,75),heat=run(48000,mode,75,true,2);assert(std::abs(heat.delta-noHeat.delta)<.00002);auto clipped=run(48000,mode,100,true,2,true);assert(clipped.peak<=dbToGain(-2)+.0001f);}
 // Fresh silence, and exact dry behavior through all three settings.
 ParallelSizzle p;p.prepare(384000,48000);for(int mode=0;mode<3;++mode){ParallelSizzle::Settings s;s.mode=mode;s.amount=100;p.setSettings(s,true);for(int i=0;i<10000;++i){float a,b;p.process(0,0,a,b);assert(a==0&&b==0);}}
 puts("Parallel Sizzle: integrated route, modes, wet amount, sub and clip checks PASS");
}
