#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace ocr::rupture::reactor_visual {
// Reference input is LINEAR output RMS. -60 dBFS = dark; -7 dBFS = near full.
inline float levelFromRms(float rms) noexcept {
    if(!std::isfinite(rms)||rms<=0.f)return 0.f;
    const float db=20.f*std::log10(std::max(rms,1.e-9f));
    return std::clamp((db+60.f)/53.f,0.f,1.f);
}
inline float smooth(float previous,float next,float attack,float release) noexcept {
    if(!std::isfinite(previous))previous=0.f;
    if(!std::isfinite(next))next=0.f;
    const float rate=next>previous?attack:release;
    return std::clamp(previous+(next-previous)*rate,0.f,1.f);
}
inline float bandFrequency(std::size_t i,std::size_t count,float sampleRate) noexcept {
    const float nyquist=std::max(2000.f,sampleRate*.5f);
    const float high=std::min(17500.f,nyquist*.87f);
    const float t=count>1?float(i)/float(count-1):0.f;
    return 35.f*std::pow(high/35.f,std::clamp(t,0.f,1.f));
}
inline std::size_t binIndex(float hz,float sampleRate,std::size_t fftSize) noexcept {
    if(fftSize<8||sampleRate<=0)return 1;
    const std::size_t last=fftSize/2-3;
    return std::clamp(std::size_t(std::max(0.f,std::round(hz*float(fftSize)/sampleRate))),std::size_t(1),last);
}
inline float spectralStrength(float linearMagnitude) noexcept {
    if(!std::isfinite(linearMagnitude)||linearMagnitude<=0.f)return 0.f;
    const float db=20.f*std::log10(std::max(linearMagnitude,1.e-9f));
    return std::clamp((db+77.f)/64.f,0.f,1.f);
}
} // namespace ocr::rupture::reactor_visual
