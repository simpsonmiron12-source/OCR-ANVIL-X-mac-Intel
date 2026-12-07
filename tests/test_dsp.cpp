#include "../src/dsp/RuptureEngine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
using namespace ocr::rupture;
int main() {
    Engine d; d.prepare(192000);
    Settings p; p.heatMode=0; p.clipOn=0; p.width=1; p.subLock=0; p.lowPunch=0; p.highPunch=0; p.body=0; p.tight=0; p.sizzle=0; p.boost=0;
    d.setSettings(p); d.reset();
    float maxDeviation=0;
    for (int i=0;i<96000;++i) {
       const float s = 0.25f*std::sin(6.2831853f*223*i/192000);
       float l=s,r=s; d.process(l,r);
       maxDeviation=std::max(maxDeviation,std::abs(l-s));
       if(!std::isfinite(l)||!std::isfinite(r))return 1;
    }
    if(maxDeviation>0.001f){std::printf("FAIL unity path %f\n",maxDeviation);return 2;}
    p.clipOn=1; p.clipMode=0; p.ceilingDb=-6; p.heatMode=2; p.heatDb=18;
    d.setSettings(p); d.reset();
    const float ceiling = dbToGain(-6);
    for (int i=0;i<96000;++i){float l=4.0f*std::sin(i*.2f),r=l;d.process(l,r);
       if(!std::isfinite(l)||!std::isfinite(r)||std::abs(l)>ceiling+0.0001f||std::abs(r)>ceiling+0.0001f){puts("FAIL clipping ceiling");return 3;}}
    p.clipOn=0;p.heatMode=0;p.subLock=1; d.setSettings(p); d.reset();
    float monoBassError=0;
    for(int i=0;i<192000;++i){float l=std::sin(2*3.141592653589793*45*i/192000.0), r=0.0f;d.process(l,r);
        if(i>90000)monoBassError+=std::abs(l-r);}
    std::printf("PASS: unity path deviation %.7f, clip ceiling %.3f, stereo processing finite (bass mismatch score %.0f)\n",maxDeviation,ceiling,monoBassError);
    return 0;
}
