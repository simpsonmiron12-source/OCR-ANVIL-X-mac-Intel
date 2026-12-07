#pragma once
#include <algorithm>
#include <cmath>
namespace ocr::rupture::monitor {
inline float rmsFromEnergy(double sumOfSquares,int sampleCount) noexcept {
    if(sampleCount<=0 || !std::isfinite(sumOfSquares) || sumOfSquares<=0.)return 0.f;
    return std::sqrt(float(sumOfSquares/double(sampleCount)));
}
inline float crestDb(float samplePeak,float rms) noexcept {
    if(!(samplePeak>0.f) || !(rms>0.f))return 0.f;
    return std::clamp(20.f*std::log10(samplePeak/rms),0.f,60.f);
}
}
