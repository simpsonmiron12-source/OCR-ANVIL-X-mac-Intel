#include "../src/dsp/AuditionBeat.h"
#include <cassert>
#include <cmath>
#include <cstdio>
int main(){
    constexpr int sampleRate=48000;
    uint32_t seed=0x12345678U;
    double energy=0,peak=0;
    for(int n=0;n<sampleRate*5;++n){
        const float sample=ocr::rupture::auditionDrumsAt(double(n)/sampleRate,seed);
        assert(std::isfinite(sample));
        assert(sample>=-.95f&&sample<=.95f);
        energy+=double(sample)*double(sample);
        peak=std::max(peak,std::abs(double(sample)));
    }
    assert(energy>100.0 && peak>.25);
    std::printf("ANVIL audition: 5 seconds non-silent stable original test beat (peak %.3f, energy %.1f) PASS\n",peak,energy);
}
