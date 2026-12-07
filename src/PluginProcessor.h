#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "dsp/RuptureEngine.h"
#include "dsp/AnvilModules.h"
#include "dsp/ThreeBandDynamics.h"
#include "dsp/AuditionBeat.h"
#include "dsp/HitIQ.h"
#include "dsp/HitIQAdaptive.h"
#include "dsp/SubForge.h"
#include "dsp/ImpactGuard.h"
#include "dsp/TruePeakMonitor.h"
#include "dsp/ResonanceSurgery.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace ocr::rupture {
class RuptureProcessor final : public juce::AudioProcessor {
public:
    RuptureProcessor();
    ~RuptureProcessor() override = default;
    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int,const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    juce::AudioProcessorValueTreeState state;
    std::atomic<float> inputPeak {0.0f}, outputPeak{0.0f}, stereoCorrelation{0.0f}, gainReductionDb{0.0f};
    // Phase 08: sample-exact block-energy telemetry, smoothed for display.
    // These are linear RMS and sample-peak values, NOT BS.1770 LUFS or certified dBTP.
    std::atomic<float> sizzleWetPeak{0.f}; // real wet-only peak, post amount / pre global processing
    std::atomic<float> inputRms{0.f}, outputRms{0.f}, outputCrestDb{0.f};
    std::array<std::atomic<float>,3> multibandGainReductionDb{};
    // Phase 03: lock-free per-event telemetry. Unlike the FFT, these records
    // are timestamped and retain a confidence and band-energy breakdown.
    static constexpr size_t hitHistorySize=128;
    struct HitSlot {
        std::atomic<uint64_t> sequence{0};
        std::atomic<double> seconds{0.0};
        std::atomic<float> peak{0.f}, confidence{0.f},attackMs{0.f},decayMs{0.f},interOnsetMs{0.f};
        std::array<std::atomic<float>,3> bands{};
        std::atomic<int> kind{3};
    };
    std::array<HitSlot,hitHistorySize> hitHistory{};
    std::atomic<uint64_t> hitSequence{0};
    std::atomic<double> hitIqTimeSeconds{0.0};
    bool readHit(uint64_t sequence,HitIQ::Event& result) const noexcept;
    void loadFactoryPreset(int index);
    // User-invoked standalone audition source: NEVER enabled automatically in a DAW.
    // Generates a rhythmic drum demo, or plays an explicitly selected WAV/AIFF file.
    bool loadAuditionAudio(const juce::File& file);
    void setAuditionEnabled(bool enabled) noexcept { auditionEnabled.store(enabled, std::memory_order_release); }
    bool isAuditionEnabled() const noexcept { return auditionEnabled.load(std::memory_order_acquire); }
    bool hasAuditionAudio() const noexcept;

    // Read-only status snapshot for the SUB FORGE GUI. The underlying meters
    // stay private and are written exclusively by the audio processor. The
    // GUI never modifies them or calls the DSP object from paint().
    struct SubForgeTelemetry {
        float reductionDb = 0.0f;
        float keyDb = -90.0f;
        float bassDb = -90.0f;
        float overlap = 0.0f;
        float correlation = 0.0f;
        float harmonics = 0.0f;
        bool externalUsed = false;
    };
    [[nodiscard]] SubForgeTelemetry readSubForgeTelemetry() const noexcept;

private:
    struct AuditionClip {
        double sampleRate = 44100.0;
        std::vector<float> left, right;
    };
    std::atomic<std::shared_ptr<const AuditionClip>> previewClip{};
    std::atomic<bool> auditionEnabled{false};
    uint64_t auditionFrame=0;
    double audioSampleRate=44100.0;
    uint32_t noiseState=0x12345678U;
    float auditionDrumSample(double t) noexcept;
    void renderAudition(juce::AudioBuffer<float>& buffer) noexcept;
    Engine engine;
    AnvilModules advanced;
    ThreeBandDynamics multiband;
    HitIQ hitIQ;
    HitIQAdaptive hitAdaptive;
    SubForge subForge;
    ImpactGuard impactGuard;
    TruePeakMonitor truePeakMonitor;
    ResonanceSurgery resonance;
public:
    // Phase 04: lock-free status for GUI visualization (no audio-thread UI calls).
    std::array<std::atomic<float>,3> adaptiveBandGains{};
    std::atomic<int> adaptiveLastKind{3};
    std::atomic<uint64_t> adaptiveAcceptedCount{0};
private:
    // Phase 05: independent lock-free telemetry for the SUB FORGE page.
    std::atomic<float> subForgeReductionDb{0.f},subForgeKeyDb{-90.f},subForgeBassDb{-90.f};
    std::atomic<float> subForgeOverlapMeter{0.f},subForgeCorrelation{0.f},subForgeHarmonicsMeter{0.f};
    std::atomic<bool> subForgeExternalUsed{false};
public:
    // Phase 07 lock-free resonance tracking telemetry for the visual editor.
    std::atomic<float> resonanceFreq1{0.f},resonanceFreq2{0.f};
    std::atomic<float> resonanceConfidence1{0.f},resonanceConfidence2{0.f};
    std::atomic<float> resonanceReduction1{0.f},resonanceReduction2{0.f},resonanceEnergyDb{-100.f};
    // Phase 06 GUI telemetry, sampled using atomics; never UI calls from DSP.
    std::atomic<float> impactReductionDb{0.f},impactAttackMeter{0.f};
    std::atomic<float> impactPeakIn{0.f},impactPeakOut{0.f},impactTruePeak{0.f};
private:
    void publishHit(const HitIQ::Event& e) noexcept;
public:
    static constexpr size_t spectrumSize=2048;
    std::array<std::atomic<float>,spectrumSize> spectrumCapture{};
    std::atomic<uint32_t> spectrumWrite{0};
    static constexpr uint32_t scopeSize=512;
    std::array<std::atomic<float>,scopeSize> scopeLeft{},scopeRight{};
    std::atomic<uint32_t> scopeWrite{0};
private:
    juce::dsp::Oversampling<float> oversampler;
    juce::AudioBuffer<float> scratch;
    std::array<std::vector<float>,2> dryDelay;
    std::array<std::vector<float>,2> rawDelay; // untouched dry for true latency-matched bypass
    size_t delayWrite = 0;
    int delayLatency = 0;
    juce::SmoothedValue<float> inputGainSmoothed, outputGainSmoothed, mixSmoothed, bypassSmoothed;
    float read(const char* id) const noexcept;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RuptureProcessor)
};
} // namespace
