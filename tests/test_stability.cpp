#include "../src/dsp/RuptureEngine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
using namespace ocr::rupture;
int main(){
    uint32_t state=0x9abff00du;
    for(const int rate : {44100,48000,96000,192000}){
        Engine engine;engine.prepare(double(rate)*4.0);
        Settings settings;
        for(int i=0;i<rate;++i){
            if(i%11000 == 0){
                const auto variant=(i/11000)%4;
                settings.heatMode=variant;
                settings.heatDb=float(variant*7);
                settings.clipOn=float(variant%2);
                settings.clipMode=variant%2;
                settings.ceilingDb=-float(variant*3);
                settings.lowPunch=1.5f*float(variant)/3;
                settings.highPunch=1.5f*float(3-variant)/3;
                settings.width=float(variant)*0.66f;
                settings.subLock=float(variant%2);
                engine.setSettings(settings);
            }
            state=1664525U*state+1013904223U;
            float l=(float((state>>8)&65535)/32768.f-1.f)*8.0f;
            float r=-l*0.7f;
            engine.process(l,r);
            if(!std::isfinite(l)||!std::isfinite(r)||std::abs(l)>16.001f||std::abs(r)>16.001f){
                std::printf("FAIL sampleRate=%d frame=%d\n",rate,i);return 1;
            }
        }
    }
    puts("PASS: sample-rate and extreme-input stability across mode transitions");return 0;
}
