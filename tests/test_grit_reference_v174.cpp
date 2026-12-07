#include "../src/dsp/AnvilModules.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <array>
using namespace ocr::rupture;
constexpr double pi=3.14159265358979323846;
static AnvilSettings referenceSettings(){
 AnvilSettings s;s.boostOn=false;s.sizzleOn=true;s.sizzleAmount=100;s.gritStyle=2;s.grit=100;s.gritTexture=65;s.gritRattle=65;s.air=45;s.gritSubProtect=70;s.gritLevelMatch=true;return s;
}
static std::array<double,9> measure(double fs,double hz,double amp,AnvilSettings s){
 AnvilModules stage;stage.prepare(fs);stage.setSettings(s,true);
 int count=0;std::array<double,9> re{},im{};
 const int skip=int(fs*8/hz),end=skip+int(fs*12/hz);
 for(int i=0;i<end;++i){double a=2*pi*hz*i/fs;float x=float(amp*std::cos(a)),l=x,r=x;stage.pre(l,r);assert(std::isfinite(l)&&std::abs(l-r)<1e-6f);
  if(i>=skip){for(int h=1;h<=9;++h){re[h-1]+=l*std::cos(h*a);im[h-1]+=l*std::sin(h*a);}++count;}}
 for(int h=0;h<9;++h)re[h]=2*std::hypot(re[h],im[h])/count;
 return re;
}
int main(){auto s=referenceSettings();
 for(double fs:{352800.,384000.,768000.})for(double hz:{33.,50.,80.}){
 auto h=measure(fs,hz,.24,s);printf("fs %.0f pitch %.0f H1 %.5f H2/H1 %.3f H3/H1 %.3f H5/H1 %.3f\n",fs,hz,h[0],h[1]/h[0],h[2]/h[0],h[4]/h[0]);
 assert(std::abs(h[0]-.24)<.005);assert(h[2]/h[0]>.35 && h[2]/h[0]<.46);assert(h[1]/h[0]>.045&&h[1]/h[0]<.22);assert(h[4]/h[0]<.04);
 }
 auto loud=measure(384000,33,.24,s);auto quiet=measure(384000,33,.06,s);assert(std::abs(loud[2]/loud[0]-quiet[2]/quiet[0])<.03);
 s.sizzleAmount=0;auto dry=measure(384000,33,.24,s);assert(dry[2]<.0001);
 s=referenceSettings();s.grit=0;auto off=measure(384000,33,.24,s);assert(off[2]<.0001);
 s=referenceSettings();s.gritSubProtect=320;auto cut=measure(384000,33,.24,s);assert(cut[2]<loud[2]*.2);
 AnvilModules tail;tail.prepare(384000);tail.setSettings(referenceSettings(),true);for(int i=0;i<384000/2;++i){float l=.2f*std::cos(2*pi*33*i/384000.),r=l;tail.pre(l,r);}for(int i=0;i<384000/2;++i){float l=0,r=0;tail.pre(l,r);if(i>384000/4)assert(std::abs(l)<.00001f);}
 puts("Reference harmonic GRIT: PASS");}
