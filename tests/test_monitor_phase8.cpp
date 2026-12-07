#include "../src/dsp/MonitorMath.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){
    using namespace ocr::rupture::monitor;
    assert(rmsFromEnergy(0.,2048)==0.f);
    assert(rmsFromEnergy(-1.,100)==0.f);
    assert(rmsFromEnergy(1.,0)==0.f);
    assert(std::abs(rmsFromEnergy(32.,128)-.5f)<1.e-6f);
    assert(std::abs(rmsFromEnergy(64.,256)-.5f)<1.e-6f); // stereo channels
    assert(std::abs(crestDb(1.f,.5f)-6.0206f)<0.001f);
    assert(crestDb(0.f,0.f)==0.f);
    assert(crestDb(.7f,.7f)==0.f);
    assert(std::isfinite(crestDb(1.f,1.e-10f)));
    assert(crestDb(1.f,1.e-10f)==60.f);
    std::cout << "Phase 08 monitor meter math passed" << std::endl;
}
