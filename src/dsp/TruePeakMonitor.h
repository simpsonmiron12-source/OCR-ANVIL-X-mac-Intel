#pragma once
// Approximate 4x true-peak meter using a 16-tap Blackman-windowed sinc
// interpolator. Stereo-linked, no allocations or locks on the audio thread.
// Reconstruction is approximate, not a certified ITU-R BS.1770 meter.
#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace ocr::rupture {
class TruePeakMonitor final {
public:
    static constexpr int taps=16, phases=4;
    void prepare() noexcept {
        constexpr double pi=3.14159265358979323846;
        for(int p=0;p<phases;++p){
            const double frac=double(p)/double(phases),position=7.0+frac;
            double sum=0;
            for(int k=0;k<taps;++k){
                const double a=double(k)-position;
                const double sinc=(std::abs(a)<1e-10)?1.0:std::sin(pi*a)/(pi*a);
                const double window=.42-.5*std::cos(2.0*pi*k/(taps-1))+.08*std::cos(4.0*pi*k/(taps-1));
                coefficients[size_t(p)][size_t(k)]=float(sinc*window);
                sum+=sinc*window;
            }
            if(sum!=0)for(auto& c:coefficients[size_t(p)])c/=float(sum);
        }
        reset();
    }
    void reset() noexcept {for(auto& ch:history)ch.fill(0.f);cursor=0;hold=0.f;initialized=false;}
    void process(float l,float r) noexcept {
        l=std::isfinite(l)?std::clamp(l,-32.f,32.f):0.f;
        r=std::isfinite(r)?std::clamp(r,-32.f,32.f):0.f;
        if(!initialized){history[0].fill(l);history[1].fill(r);initialized=true;}
        history[0][cursor]=l;
        history[1][cursor]=r;
        float local=std::max(std::abs(l),std::abs(r));
        for(int phase=0;phase<phases;++phase){
            float left=0.f,right=0.f;
            for(int k=0;k<taps;++k){
                const size_t idx=(cursor+size_t(taps)-size_t(k))%size_t(taps);
                const float coef=coefficients[size_t(phase)][size_t(k)];
                left+=coef*history[0][idx];
                right+=coef*history[1][idx];
            }
            local=std::max({local,std::abs(left),std::abs(right)});
        }
        hold=std::max(local,hold*.99997f);
        cursor=(cursor+1)%size_t(taps);
    }
    float peak() const noexcept {return hold;}
private:
    std::array<std::array<float,taps>,phases> coefficients{};
    std::array<std::array<float,taps>,2> history{};
    size_t cursor=0;
    float hold=0.f;
    bool initialized=false;
};
}
