#pragma once
// Audio-only test sound, NEVER injected unless the user clicks DEMO or LOAD WAV.
// Original, deterministic 140 BPM drum loop with real kick pitch envelope,
// snare noise transient and offbeat hats. Portable (no JUCE) for unit tests.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ocr::rupture {
inline float auditionDrumsAt(double t,uint32_t& noiseState) noexcept {
    constexpr double pi=3.1415926535897932384626433832795;
    const double beatsPerSecond=140.0/60.0;
    const double beatPhase=std::fmod(t*beatsPerSecond,1.0);
    const int64_t beatIndex=static_cast<int64_t>(std::floor(t*beatsPerSecond));
    const double kTime=beatPhase/beatsPerSecond;
    // Pitch envelope + decay makes a 55 Hz kick with a click transient.
    const double kick=.65*std::exp(-kTime*22.0)*
        std::sin(2.0*pi*(54.0*kTime+5.5*(1-std::exp(-kTime*34.0))));
    noiseState^=noiseState<<13;
    noiseState^=noiseState>>17;
    noiseState^=noiseState<<5;
    const double noise=double(int32_t(noiseState&0xffffU))/32768.0-1.0;
    // Backbeat on beats two and four, transient snare decay.
    const double snare=(beatIndex%4==1 || beatIndex%4==3)
        ? .28*std::exp(-kTime*25)*noise : 0.0;
    const double eighthT=std::fmod(t*beatsPerSecond*2.0,1.0)/(beatsPerSecond*2.0);
    const double hat=.037*std::exp(-eighthT*80)*noise;
    return static_cast<float>(std::clamp(kick+snare+hat,-0.95,0.95));
}
}
