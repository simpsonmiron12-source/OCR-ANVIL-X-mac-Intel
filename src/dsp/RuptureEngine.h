#pragma once
// OCR RUPTURE: original, platform-independent stereo sample processor.
// Realtime safe: no allocation, locking or I/O in process().
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ocr::rupture {

struct Settings {
    float lowPunch = 0.30f;     // 0..1.5
    float highPunch = 0.35f;    // 0..1.5
    float attackMs = 1.2f;
    float releaseMs = 78.0f;
    float bodyHoldMs = 120.0f;
    float bodyDecayMs = 412.0f;
    float body = 0.18f;         // 0..1
    float tight = 0.25f;        // 0..1
    float boost = 0.10f;        // 0..1
    float sizzle = 0.08f;       // 0..1
    float heatDb = 2.5f;       // 0..24
    float clipDriveDb = 0.0f;  // 0..18
    float ceilingDb = -1.0f;   // -12..0
    float width = 1.0f;        // 0..2
    float subLock = 1.0f;      // 0/1
    float clipOn = 1.0f;       // 0/1
    int heatMode = 0;          // 0 clean / 1 warm / 2 grit / 3 fold
    int clipMode = 1;          // 0 hard / 1 soft
};

inline float dbToGain (float dB) noexcept { return std::pow (10.0f, dB * 0.05f); }
inline float clamp (float x, float a, float b) noexcept { return std::min (b, std::max (a, x)); }
inline float finiteOrZero (float x) noexcept { return std::isfinite(x) ? x : 0.0f; }

class Engine {
public:
    void prepare (double newSampleRate) noexcept {
        sampleRate = std::max(8000.0, newSampleRate);
        crossAlpha = onePole(135.0);
        for (auto& channelFilters : subHighPass)
            for (auto& filter : channelFilters) filter.setHighPass(sampleRate,115.0);
        mudLoAlpha = onePole(170.0);
        mudHiAlpha = onePole(520.0);
        airAlpha = onePole(3200.0);
        fastAlpha = onePoleTime(0.0030);
        slowAlpha = onePoleTime(0.074);
        sustainAlpha = onePoleTime(0.100);
        smoothAlpha = onePoleTime(0.012);
        sideDelaySamples=std::clamp(int(sampleRate*0.00065),1,int(sideDelay.size()-1));
        reset();
    }
    void reset() noexcept {
        low = mudLo = mudHi = air = {0.0f, 0.0f};
        for (auto& channelFilters : subHighPass)
            for (auto& filter : channelFilters) filter.reset();
        fastLow = slowLow = fastHigh = slowHigh = sustainEnv = 0.0f;
        current = target;
        sideDelay.fill(0.0f);
        sideWrite=0;
        lastGainReduction = 0.0f;
    }
    void setSettings (Settings next) noexcept {
        next.lowPunch = clamp(next.lowPunch, 0.0f, 1.5f);
        next.attackMs = clamp(next.attackMs, 0.1f, 50.f);
        next.releaseMs = clamp(next.releaseMs, 10.f, 1000.f);
        next.bodyHoldMs = clamp(next.bodyHoldMs, 1.f, 1000.f);
        next.bodyDecayMs = clamp(next.bodyDecayMs, 5.f, 2500.f);
        fastAlpha=onePoleTime(next.attackMs*0.001);
        slowAlpha=onePoleTime(next.releaseMs*0.001);
        bodyHoldAlpha=onePoleTime(next.bodyHoldMs*0.001);
        bodyDecayAlpha=onePoleTime(next.bodyDecayMs*0.001);
        next.highPunch = clamp(next.highPunch, 0.0f, 1.5f);
        next.body = clamp(next.body, 0.0f, 1.0f);
        next.tight = clamp(next.tight, 0.0f, 1.0f);
        next.boost = clamp(next.boost, 0.0f, 1.0f);
        next.sizzle = clamp(next.sizzle, 0.0f, 1.0f);
        next.heatDb = clamp(next.heatDb, 0.0f, 24.0f);
        next.clipDriveDb = clamp(next.clipDriveDb, 0.0f, 18.0f);
        next.ceilingDb = clamp(next.ceilingDb, -12.0f, 0.0f);
        next.width = clamp(next.width, 0.0f, 2.0f);
        next.subLock = clamp(next.subLock, 0.0f, 1.0f);
        next.clipOn = clamp(next.clipOn, 0.0f, 1.0f);
        next.heatMode = std::clamp(next.heatMode, 0, 3);
        next.clipMode = std::clamp(next.clipMode, 0, 1);
        target = next;
    }

    // Four-times oversampled input recommended. Shared stereo detectors preserve stereo stability.
    void process(float& left,float& right) noexcept {
        processWithParallel(left,right,[](float,float,float& a,float& b) noexcept {a=b=0.f;});
    }
    template<class ParallelBranch>
    void processWithParallel(float& left,float& right,ParallelBranch&& branch) noexcept {
        smooth(current.lowPunch, target.lowPunch);
        smooth(current.highPunch, target.highPunch);
        smooth(current.body, target.body);
        smooth(current.tight, target.tight);
        smooth(current.boost, target.boost);
        smooth(current.sizzle, target.sizzle);
        smooth(current.heatDb, target.heatDb);
        smooth(current.clipDriveDb, target.clipDriveDb);
        smooth(current.ceilingDb, target.ceilingDb);
        smooth(current.width, target.width);
        smooth(current.subLock, target.subLock);
        smooth(current.clipOn, target.clipOn);
        current.heatMode = target.heatMode;
        current.clipMode = target.clipMode;

        float x[2] { clamp(finiteOrZero(left), -16.0f, 16.0f), clamp(finiteOrZero(right), -16.0f, 16.0f) };
        float lo[2], hi[2];
        for (int ch=0; ch<2; ++ch) {
            low[ch] += crossAlpha * (x[ch] - low[ch]);
            lo[ch] = low[ch];
            hi[ch] = x[ch] - lo[ch]; // complementary split (perfect summation before nonlinearities)
        }

        const float lowLevel = std::max(std::abs(lo[0]), std::abs(lo[1]));
        const float highLevel = std::max(std::abs(hi[0]), std::abs(hi[1]));
        fastLow += fastAlpha*(lowLevel-fastLow);
        slowLow += slowAlpha*(lowLevel-slowLow);
        fastHigh += fastAlpha*(highLevel-fastHigh);
        slowHigh += slowAlpha*(highLevel-slowHigh);
        const float transientLow = clamp((fastLow-slowLow)/(slowLow+0.035f), 0.0f, 1.7f);
        const float transientHigh = clamp((fastHigh-slowHigh)/(slowHigh+0.035f), 0.0f, 1.7f);
        const float lowGain = 1.0f + current.lowPunch * transientLow * 0.82f;
        const float highGain = 1.0f + current.highPunch * transientHigh * 0.86f;
        const float sustainFactor = clamp(slowLow / (fastLow + 0.025f), 0.0f, 1.0f);
        const float holdTarget = sustainFactor;
        sustainEnv += (holdTarget>sustainEnv?bodyHoldAlpha:bodyDecayAlpha)*(holdTarget-sustainEnv);
        const float bodyGain = 1.0f + current.body * sustainEnv * 0.62f;

        for (int ch=0; ch<2; ++ch) {
            float v = lo[ch]*lowGain*bodyGain + hi[ch]*highGain;
            // Broad low enhancement with energy-derived, capped compensation.
            v += (lo[ch] * (0.17f * current.boost));
            mudLo[ch] += mudLoAlpha*(v - mudLo[ch]);
            mudHi[ch] += mudHiAlpha*(v - mudHi[ch]);
            // Adaptive 170-520 Hz cleanup, leaves sub frequencies intact.
            const float mud = mudHi[ch] - mudLo[ch];
            const float buildup = clamp((slowLow + slowHigh - 0.10f)*1.35f, 0.0f, 1.0f);
            v -= mud * (0.12f + 0.33f * buildup) * current.tight;
            air[ch] += airAlpha*(v-air[ch]);
            v += (v-air[ch]) * current.sizzle * 0.14f;
            x[ch] = v;
        }
        // 4th-order Butterworth high-pass isolates upper stereo information.
        // Bass is the complementary residual so the sum stays mathematically exact.
        // This gives strong sub-mono isolation even near the 115 Hz crossover.
        float bass[2], rest[2];
        for (int ch=0; ch<2; ++ch) {
            const float top = subHighPass[ch][1].tick(subHighPass[ch][0].tick(x[ch]));
            rest[ch] = top;
            bass[ch] = x[ch] - top;
        }
        const float bassMid = (bass[0]+bass[1])*0.5f;
        const float upperMid = (rest[0]+rest[1])*0.5f;
        const float upperSide = (rest[0]-rest[1])*0.5f * current.width;
        // Unlike a plain M/S gain multiplier, this adds optional above-sub
        // decorrelation for MONO 808s. Low frequencies stay phase-anchored.
        const size_t tap=(sideWrite+sideDelay.size()-size_t(sideDelaySamples))%sideDelay.size();
        const float delayed=sideDelay[tap];
        sideDelay[sideWrite]=upperMid;
        sideWrite=(sideWrite+1)%sideDelay.size();
        const float stereoized=(upperMid-delayed)*.16f*std::max(0.f,current.width-1.f);
        const float anchorStrength = current.subLock;
        x[0] = bass[0] * (1.0f-anchorStrength) + bassMid*anchorStrength + upperMid+upperSide+stereoized;
        x[1] = bass[1] * (1.0f-anchorStrength) + bassMid*anchorStrength + upperMid-upperSide-stereoized;

        float deltaL=0.f,deltaR=0.f;
        branch(x[0],x[1],deltaL,deltaR);
        const float drive = dbToGain(current.heatDb);
        const float driveNorm = 1.0f / (1.0f + 0.045f * current.heatDb);
        for (int c=0;c<2;++c) {
            float& v=x[c];
            v = shape(v, drive, driveNorm, current.heatMode);
            v += c==0?deltaL:deltaR;
            const float ceiling = dbToGain(current.ceilingDb);
            const float clipInput = v * dbToGain(current.clipDriveDb);
            const float hard = clamp(clipInput,-ceiling,ceiling);
            // S-shaped clipper constrained to the ceiling; final sample limiter protects ceiling.
            const float soft = ceiling * std::tanh(clipInput / std::max(ceiling,0.001f));
            const float clipped = current.clipMode == 0 ? hard : soft;
            v = v * (1.0f-current.clipOn) + clipped*current.clipOn;
            v = finiteOrZero(clamp(v, -16.0f, 16.0f));
        }
        left = x[0]; right=x[1];
        lastGainReduction = (current.clipOn > 0.5f)
             ? clamp(std::max(0.0f, std::max(std::abs(x[0]),std::abs(x[1])) - dbToGain(current.ceilingDb)),0.0f,1.0f)
             : 0.0f;
    }
private:
    struct HighPass {
        double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        void reset() noexcept {z1=z2=0;}
        void setHighPass(double rate,double frequency) noexcept {
            constexpr double pi = 3.14159265358979323846;
            const double w=2*pi*frequency/rate;
            const double c=std::cos(w), sn=std::sin(w);
            const double alpha=sn/(2.0*0.7071067811865476);
            const double a0=1.0+alpha;
            b0=(1+c)*0.5/a0;
            b1=-(1+c)/a0;
            b2=b0;
            a1=-2*c/a0;
            a2=(1-alpha)/a0;
            reset();
        }
        float tick(float x) noexcept {
            const double y=b0*x+z1;
            z1=b1*x-a1*y+z2;
            z2=b2*x-a2*y;
            return static_cast<float>(y);
        }
    };
    float shape(float value, float drive, float norm, int mode) const noexcept {
        switch(mode) {
          case 0: return value; // clean: drive knob neutral if heat mode Clean
          case 1: { // asymmetrical warm tube
            const float a = std::tanh(drive*(value + 0.08f)) - std::tanh(drive*0.08f);
            return a * norm;
          }
          case 2: return std::tanh(drive*value*1.35f) * norm;
          default: { // sine folding, smoothed at high amplitudes
            const float v=drive*value;
            return (0.72f*std::sin(clamp(v,-6.0f,6.0f)) + 0.28f*std::tanh(v)) * norm;
          }
        }
    }
    float onePole(double cutoff) const noexcept {
        constexpr double pi = 3.14159265358979323846;
        return float(1.0 - std::exp(-2.0*pi*cutoff/sampleRate));
    }
    float onePoleTime(double seconds) const noexcept {
        return float(1.0 - std::exp(-1.0/(seconds*sampleRate)));
    }
    void smooth(float& x,float t) noexcept { x += smoothAlpha*(t-x); }
    double sampleRate = 192000.0;
    float crossAlpha=0.005f, mudLoAlpha=0.005f, mudHiAlpha=0.005f;
    float airAlpha=0.05f, fastAlpha=0.01f, slowAlpha=0.001f, sustainAlpha=0.001f, smoothAlpha=0.001f;
    float bodyHoldAlpha=0.01f,bodyDecayAlpha=0.001f;
    std::array<float,2> low{},mudLo{},mudHi{},air{};
    std::array<float,2048> sideDelay{};
    size_t sideWrite=0;
    int sideDelaySamples=150;
    std::array<std::array<HighPass,2>,2> subHighPass{};
    float fastLow=0,slowLow=0,fastHigh=0,slowHigh=0,sustainEnv=0;
    float lastGainReduction=0;
    Settings current{},target{};
};
}
