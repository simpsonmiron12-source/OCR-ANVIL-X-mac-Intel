#include "dsp/MonitorMath.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "FactoryPresets.h"
#include <algorithm>
#include <cmath>

namespace ocr::rupture {

RuptureProcessor::SubForgeTelemetry RuptureProcessor::readSubForgeTelemetry() const noexcept {
    // Relaxed atomics are sufficient for informational meters. Values may be
    // from neighboring audio samples but are individually race-free.
    SubForgeTelemetry t;
    t.reductionDb = subForgeReductionDb.load(std::memory_order_relaxed);
    t.keyDb = subForgeKeyDb.load(std::memory_order_relaxed);
    t.bassDb = subForgeBassDb.load(std::memory_order_relaxed);
    t.overlap = subForgeOverlapMeter.load(std::memory_order_relaxed);
    t.correlation = subForgeCorrelation.load(std::memory_order_relaxed);
    t.harmonics = subForgeHarmonicsMeter.load(std::memory_order_relaxed);
    t.externalUsed = subForgeExternalUsed.load(std::memory_order_relaxed);
    return t;
}


namespace {
using P = juce::ParameterID;
using Range = juce::NormalisableRange<float>;
std::unique_ptr<juce::RangedAudioParameter> f(const char* id, const char* label,float lo,float hi,float def,float step=0.01f){
    return std::make_unique<juce::AudioParameterFloat>(P{id,1},label,Range(lo,hi,step),def);
}
std::unique_ptr<juce::RangedAudioParameter> choice(const char* id,const char* label,juce::StringArray labels,int index){
    return std::make_unique<juce::AudioParameterChoice>(P{id,1},label,std::move(labels),index);
}
std::unique_ptr<juce::RangedAudioParameter> boolean(const char* id,const char* label,bool def){
    return std::make_unique<juce::AudioParameterBool>(P{id,1},label,def);
}
}

juce::AudioProcessorValueTreeState::ParameterLayout RuptureProcessor::createParameterLayout(){
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(f("input", "Input", -24, 24, 0, .1f));
    layout.add(f("output", "Output", -24, 12, -6, .1f));
    layout.add(f("mix", "Mix", 0, 100, 100, .1f));
    layout.add(f("lowPunch", "Low Punch", 0, 150, 30, .1f));
    layout.add(f("highPunch", "High Punch", 0, 150, 35, .1f));
    layout.add(f("body", "Body", 0, 100, 18, .1f));
    layout.add(f("tight", "Tight", 0, 100, 25, .1f));
    layout.add(f("boost", "Boost", 0, 100, 10, .1f));
    layout.add(f("sizzle", "Sizzle", 0, 100, 8, .1f));
    layout.add(choice("sizzleMode", "Sizzle Character", {"GRIT", "CRUSH", "EXCITER"}, 0));
    layout.add(choice("boostMode", "Boost Character", {"KICK 1", "KICK 2", "SNARE", "RESONATOR"}, 0));
    layout.add(f("heat", "Heat", 0, 24, 2.5f, .1f));
    layout.add(choice("heatMode", "Heat Character", {"CLEAN", "WARM", "GRIT", "FOLD"}, 1));
    layout.add(f("clipDrive", "Clip Drive", 0, 18, 0, .1f));
    layout.add(f("ceiling", "Ceiling", -12, 0, -1, .1f));
    layout.add(choice("clipMode", "Clip Shape", {"HARD", "SOFT"}, 1));
    layout.add(boolean("clipOn", "Clip Enable", true));
    layout.add(f("width", "Stereo Width", 0, 200, 100, .1f));
    layout.add(boolean("subLock", "Sub Mono", true));
    layout.add(boolean("bypass", "Bypass", false));
    // ANVIL X: every pictured module is parameterized and saved with the host state.
    layout.add(f("punchAttack", "Punch Attack ms", .1f, 50.f, 1.2f, .1f));
    layout.add(f("punchRelease", "Punch Release ms", 10.f, 1000.f, 78.f, 1.f));
    layout.add(f("bodyHold", "Body Hold ms", 1.f, 1000.f, 120.f, 1.f));
    layout.add(f("bodyDecay", "Body Decay ms", 5.f, 2500.f, 412.f, 1.f));
    layout.add(f("boostFreq", "Boost Frequency", 25.f, 1500.f, 56.f, 1.f));
    layout.add(f("boostQ", "Boost Q", .25f, 6.f, .72f, .01f));
    layout.add(f("air", "Sizzle Air", 0, 100, 24.f, 1.f));
    layout.add(f("grit", "Sizzle Grit", 0, 100, 18.f, 1.f));
    // SIZZLE LAB: additive, compatible parameters. Old SizzleMode/grit IDs stay intact.
    layout.add(choice("gritStyle", "Grit Style", {"CLEAN GRIT", "TRUNK GRIT"}, 0));
    layout.add(boolean("gritReference", "808 Harmonic GRIT", false));
    layout.add(f("gritTexture", "Grit Texture", 0, 100, 45.f, 1.f));
    layout.add(f("gritRattle", "Trunk Rattle", 0, 100, 40.f, 1.f));
    layout.add(f("gritSubProtect", "Grit Sub Protect Hz", 70.f, 320.f, 160.f, 1.f));
    layout.add(boolean("gritLevelMatch", "Grit RMS Match", true));
    layout.add(f("hpf", "High-Pass Hz", 20, 4000, 20.f, 1.f));
    layout.add(f("lpf", "Low-Pass Hz", 500, 20000, 20000.f, 1.f));
    layout.add(f("tilt", "Filter Tilt dB", -12.f, 12.f, 0.f, .1f));
    layout.add(f("eq1", "EQ 1 Gain", -12, 12, 3.f, .1f));
    layout.add(f("eq2", "EQ 2 Gain", -12, 12, -2.f, .1f));
    layout.add(f("eq3", "EQ 3 Gain", -12, 12, 2.5f, .1f));
    layout.add(f("eq4", "EQ 4 Gain", -12, 12, 3.f, .1f));
    layout.add(f("eqFreq1", "EQ Band 1 Hz", 25, 500, 60.f, 1.f));
    layout.add(f("eqFreq2", "EQ Band 2 Hz", 80, 2000, 250.f, 1.f));
    layout.add(f("eqFreq3", "EQ Band 3 Hz", 500, 8000, 2500.f, 1.f));
    layout.add(f("eqFreq4", "EQ Band 4 Hz", 2000, 20000, 10000.f, 1.f));
    layout.add(f("mbLow", "Multiband Low dB", -12, 12, 0.f, .1f));
    layout.add(f("mbMid", "Multiband Mid dB", -12, 12, 0.f, .1f));
    layout.add(f("mbHigh", "Multiband High dB", -12, 12, 0.f, .1f));
    // Phase 02: Dedicated 3-way dynamics. Existing mbLow/Mid/High IDs remain
    // output trims for backwards-compatible factory/user presets and automation.
    layout.add(f("mbXoverLow", "MB Low Crossover Hz", 45.f, 800.f, 150.f, 1.f));
    layout.add(f("mbXoverHigh", "MB High Crossover Hz", 1200.f, 14000.f, 4000.f, 1.f));
    for(const auto* prefix : {"mbLow", "mbMid", "mbHigh"}) {
        const juce::String p(prefix);
        const juce::String label=p.replace("mb", "MB ");
        layout.add(f((p+"Threshold").toRawUTF8(), (label+" Threshold dB").toRawUTF8(), -72.f, 0.f, -20.f, .1f));
        layout.add(f((p+"Ratio").toRawUTF8(), (label+" Ratio").toRawUTF8(), 1.f, 20.f, 2.f, .1f));
        layout.add(f((p+"Attack").toRawUTF8(), (label+" Attack ms").toRawUTF8(), .1f, 150.f, 12.f, .1f));
        layout.add(f((p+"Release").toRawUTF8(), (label+" Release ms").toRawUTF8(), 5.f, 2500.f, 100.f, 1.f));
        layout.add(f((p+"Knee").toRawUTF8(), (label+" Knee dB").toRawUTF8(), 0.f, 24.f, 6.f, .1f));
        layout.add(f((p+"Makeup").toRawUTF8(), (label+" Makeup dB").toRawUTF8(), -18.f, 18.f, 0.f, .1f));
        layout.add(choice((p+"Mode").toRawUTF8(), (label+" Mode").toRawUTF8(), {"COMP", "EXPAND"}, 0));
        layout.add(boolean((p+"Enabled").toRawUTF8(), (label+" Enable").toRawUTF8(), true));
        layout.add(boolean((p+"Mute").toRawUTF8(), (label+" Mute").toRawUTF8(), false));
    }
    // Phase 03 HIT IQ is analysis-only: toggling it never changes the audio.
    layout.add(boolean("hitIqEnabled", "HIT IQ Analyze", true));
    layout.add(f("hitIqSensitivity", "HIT IQ Sensitivity %", 25.f, 300.f, 100.f, 1.f));
    layout.add(f("hitIqConfidence", "HIT IQ Minimum Confidence %", 0.f, 100.f, 35.f, 1.f));
    // Phase 04: separate opt-in adaptive processing; Phase 03 DETECT still works alone.
    layout.add(boolean("hitAdaptOn", "HIT IQ Adaptive Enable", false));
    layout.add(f("hitAdaptStrength", "HIT IQ Adaptive Strength %", 0.f, 100.f, 65.f, 1.f));
    layout.add(f("hitAdaptReaction", "HIT IQ Reaction ms", 15.f, 250.f, 80.f, 1.f));
    layout.add(choice("hitAdaptOverride", "HIT IQ Override", {"AUTO", "KICK", "SNARE", "HAT"}, 0));
    // Phase 05 SUB FORGE: all new IDs are opt-in to protect legacy DAW projects.
    layout.add(boolean("subForgeOn", "SUB FORGE Enable", false));
    layout.add(choice("subForgeKey", "SUB FORGE Key Source", {"AUTO", "SIDECHAIN", "INTERNAL"}, 0));
    layout.add(f("subForgeFreq", "SUB FORGE Focus Hz", 45.f, 300.f, 125.f, 1.f));
    layout.add(f("subForgeThreshold", "SUB FORGE Threshold dB", -54.f, 0.f, -28.f, .1f));
    layout.add(f("subForgeDuck", "SUB FORGE Duck dB", 0.f, 18.f, 6.f, .1f));
    layout.add(f("subForgeAttack", "SUB FORGE Attack ms", .2f, 50.f, 2.f, .1f));
    layout.add(f("subForgeRelease", "SUB FORGE Release ms", 20.f, 600.f, 140.f, 1.f));
    layout.add(f("subForgeOverlap", "SUB FORGE Overlap %", 0.f, 100.f, 100.f, 1.f));
    layout.add(f("subForgeHarmonics", "SUB FORGE Harmonics %", 0.f, 100.f, 0.f, 1.f));
    layout.add(f("subForgeColor", "SUB FORGE Harmonic Color %", 0.f, 100.f, 50.f, 1.f));
    layout.add(boolean("subForgeMono", "SUB FORGE Mono Bass", true));
    // Phase 06 IMPACT GUARD: opt-in transient-aware clipping. Keep legacy
    // clipDrive/clipMode/ceiling IDs untouched for previously saved projects.
    layout.add(boolean("impactOn", "IMPACT GUARD Enable", false));
    layout.add(f("impactDrive", "IMPACT GUARD Drive dB", 0.f, 24.f, 6.f, .1f));
    layout.add(f("impactSustain", "IMPACT GUARD Sustain dB", 0.f, 18.f, 3.f, .1f));
    layout.add(f("impactCeiling", "IMPACT GUARD Ceiling dB", -12.f, 0.f, -1.f, .1f));
    layout.add(f("impactProtect", "IMPACT GUARD Transient Preserve %", 0.f, 100.f, 65.f, 1.f));
    layout.add(f("impactAttack", "IMPACT GUARD Attack ms", .1f, 30.f, 1.5f, .1f));
    layout.add(f("impactRelease", "IMPACT GUARD Release ms", 5.f, 600.f, 100.f, 1.f));
    layout.add(choice("impactShape", "IMPACT GUARD Shape", {"SOFT", "HARD", "HYBRID"}, 2));
    // Always run the nonlinear stage at fixed 8x. This setting controls the
    // peak detector/readout resolution, NOT dynamic host oversampler quality.
    layout.add(choice("impactDetector", "IMPACT GUARD Peak Detector Rate", {"2X", "4X", "8X"}, 2));
    layout.add(boolean("impactPeakSafety", "IMPACT GUARD Peak Safety", true));
    // Phase 07: two dynamic resonance cuts; disabled by default for saved-project compatibility.
    layout.add(boolean("resonanceOn", "RESONANCE SURGERY Enable", false));
    layout.add(choice("resonanceMode", "RESONANCE SURGERY Mode", {"AUTO", "TUNED"}, 0));
    layout.add(f("resonanceAmount", "RESONANCE Amount %", 0.f, 100.f, 65.f, 1.f));
    layout.add(f("resonanceSensitivity", "RESONANCE Sensitivity %", 0.f, 100.f, 55.f, 1.f));
    layout.add(f("resonanceFreq1", "RESONANCE Center 1 Hz", 55.f, 8000.f, 210.f, 1.f));
    layout.add(f("resonanceFreq2", "RESONANCE Center 2 Hz", 55.f, 8000.f, 1080.f, 1.f));
    layout.add(f("resonanceQ", "RESONANCE Cut Width Q", .75f, 16.f, 5.f, .05f));
    layout.add(f("resonanceDecay", "RESONANCE Recovery ms", 35.f, 1800.f, 260.f, 1.f));
    layout.add(f("resonanceProtect", "RESONANCE Attack Protect ms", 0.f, 85.f, 18.f, 1.f));
    layout.add(f("resonanceSubSafe", "RESONANCE Preserve Sub Below Hz", 25.f, 180.f, 45.f, 1.f));
    layout.add(f("resonanceMix", "RESONANCE Mix %", 0.f, 100.f, 100.f, 1.f));
    layout.add(f("dynThreshold", "Comp Threshold", -36, 0, -12.f, .1f));
    layout.add(f("dynRatio", "Comp Ratio", 1, 12, 4.f, .1f));
    layout.add(f("dynAttack", "Comp Attack ms", .5f, 100.f, 10.f, .1f));
    layout.add(f("dynRelease", "Comp Release ms", 10, 1000, 120.f, 1.f));
    layout.add(boolean("punchOn", "Punch Enable", true));
    layout.add(boolean("bodyOn", "Body Enable", true));
    layout.add(boolean("boostOn", "Boost Enable", true));
    layout.add(boolean("heatOn", "Heat Enable", true));
    layout.add(boolean("sizzleOn", "Sizzle Enable", true));
    layout.add(boolean("widthOn", "Width Enable", true));
    layout.add(boolean("filterOn", "Filter Enable", false));
    layout.add(boolean("eqOn", "EQ Enable", false));
    layout.add(boolean("mbOn", "Multiband Enable", false));
    layout.add(boolean("dynamicsOn", "Dynamics Enable", false));
    layout.add(boolean("exciterOn", "Exciter Enable", false));
    layout.add(boolean("limiterOn", "Limiter Enable", false));
    layout.add(choice("bandSolo", "Band Solo", {"ALL", "LOW", "MID", "HIGH"}, 0));
    layout.add(boolean("sizzleParallel", "Sizzle Parallel Engine", true));
    return layout;
}

RuptureProcessor::RuptureProcessor()
    : AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true)
                                      .withInput("Sidechain",juce::AudioChannelSet::stereo(),false)
                                      .withOutput("Output",juce::AudioChannelSet::stereo(),true)),
      state(*this,nullptr,"RUPTURE_STATE",createParameterLayout()),
      oversampler(2,3,juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR,true,true) {
    loadFactoryPreset(2); // default state and visible 808 CRUSH name actually agree
}

bool RuptureProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    const auto output=layout.getMainOutputChannelSet();
    if(output!=juce::AudioChannelSet::mono() && output!=juce::AudioChannelSet::stereo()) return false;
    if(layout.getMainInputChannelSet()!=output)return false;
    const auto sidechain=layout.getChannelSet(true,1);
    return sidechain.isDisabled() || sidechain==juce::AudioChannelSet::mono()
                                  || sidechain==juce::AudioChannelSet::stereo();
}

float RuptureProcessor::read(const char* id) const noexcept {
    const auto* p = state.getRawParameterValue(id);
    return p ? p->load(std::memory_order_relaxed) : 0.0f;
}

void RuptureProcessor::prepareToPlay (double sr,int block) {
    audioSampleRate=sr;
    const auto maxBlock=juce::jmax(64,block);
    oversampler.reset();
    oversampler.initProcessing(static_cast<size_t>(maxBlock));
    delayLatency=juce::jmax(0,juce::roundToInt(oversampler.getLatencyInSamples()));
    setLatencySamples(delayLatency);
    scratch.setSize(2,maxBlock,false,true,true);
    for(auto& d:dryDelay) d.assign(static_cast<size_t>(juce::jmax(1024,delayLatency+maxBlock+16)),0.0f);
    for(auto& d:rawDelay) d.assign(dryDelay[0].size(),0.f);
    delayWrite=0;
    engine.prepare(sr*8.0);
    advanced.prepare(sr*8.0,sr);
    sizzleWetPeak.store(0.f,std::memory_order_relaxed);
    multiband.prepare(sr);
    hitIQ.prepare(sr);
    hitAdaptive.prepare(sr);
    subForge.prepare(sr);
    impactGuard.prepare(sr*8.0);
    resonance.prepare(sr);
    truePeakMonitor.prepare();
    resonanceFreq1.store(0.f,std::memory_order_relaxed);
    resonanceFreq2.store(0.f,std::memory_order_relaxed);
    resonanceConfidence1.store(0.f,std::memory_order_relaxed);
    resonanceConfidence2.store(0.f,std::memory_order_relaxed);
    resonanceReduction1.store(0.f,std::memory_order_relaxed);
    resonanceReduction2.store(0.f,std::memory_order_relaxed);
    resonanceEnergyDb.store(-100.f,std::memory_order_relaxed);
    impactReductionDb.store(0.f,std::memory_order_relaxed);
    impactAttackMeter.store(0.f,std::memory_order_relaxed);
    impactPeakIn.store(0.f,std::memory_order_relaxed);
    impactPeakOut.store(0.f,std::memory_order_relaxed);
    impactTruePeak.store(0.f,std::memory_order_relaxed);
    subForgeReductionDb.store(0.f,std::memory_order_relaxed);
    subForgeKeyDb.store(-90.f,std::memory_order_relaxed);
    subForgeBassDb.store(-90.f,std::memory_order_relaxed);
    subForgeOverlapMeter.store(0.f,std::memory_order_relaxed);
    subForgeCorrelation.store(0.f,std::memory_order_relaxed);
    subForgeHarmonicsMeter.store(0.f,std::memory_order_relaxed);
    subForgeExternalUsed.store(false,std::memory_order_relaxed);
    for(auto& gain:adaptiveBandGains)gain.store(1.f,std::memory_order_relaxed);
    adaptiveLastKind.store(3,std::memory_order_relaxed);
    adaptiveAcceptedCount.store(0,std::memory_order_relaxed);
    hitSequence.store(0,std::memory_order_release);
    hitIqTimeSeconds.store(0.0,std::memory_order_release);
    for(auto& hit:hitHistory)hit.sequence.store(0,std::memory_order_relaxed);
    for(auto& meter:multibandGainReductionDb)meter.store(0.f,std::memory_order_relaxed);
    for(auto& slot:spectrumCapture)slot.store(0.f,std::memory_order_relaxed);
    spectrumWrite.store(0,std::memory_order_relaxed);
    for(auto& slot:scopeLeft)slot.store(0.f,std::memory_order_relaxed);
    for(auto& slot:scopeRight)slot.store(0.f,std::memory_order_relaxed);
    scopeWrite.store(0,std::memory_order_relaxed);
    inputGainSmoothed.reset(sr,0.012);
    outputGainSmoothed.reset(sr,0.012);
    mixSmoothed.reset(sr,0.012);
    bypassSmoothed.reset(sr,0.010);
    inputGainSmoothed.setCurrentAndTargetValue(dbToGain(read("input")));
    outputGainSmoothed.setCurrentAndTargetValue(dbToGain(read("output")));
    mixSmoothed.setCurrentAndTargetValue(read("mix")*.01f);
    bypassSmoothed.setCurrentAndTargetValue(read("bypass")>.5f?1.f:0.f);
}
void RuptureProcessor::releaseResources() { oversampler.reset(); }

bool RuptureProcessor::loadAuditionAudio(const juce::File& file) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto reader=std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(file));
    if(!reader || reader->lengthInSamples<=0 || reader->sampleRate<8000.0
       || reader->lengthInSamples>juce::int64(reader->sampleRate*90.0)) return false;
    const int numSamples=static_cast<int>(reader->lengthInSamples);
    if(numSamples<=0 || reader->numChannels==0)return false;
    juce::AudioBuffer<float> decoded(2,numSamples);
    if(!reader->read(&decoded,0,numSamples,0,true,true))return false;
    auto next=std::make_shared<AuditionClip>();
    next->sampleRate=reader->sampleRate;
    next->left.assign(decoded.getReadPointer(0),decoded.getReadPointer(0)+numSamples);
    if(reader->numChannels>1)
        next->right.assign(decoded.getReadPointer(1),decoded.getReadPointer(1)+numSamples);
    else next->right=next->left;
    previewClip.store(next,std::memory_order_release);
    // Do not modify auditionFrame: owned by audio thread, supports sample-safe swapping.
    return true;
}
bool RuptureProcessor::hasAuditionAudio() const noexcept {
    return previewClip.load(std::memory_order_acquire)!=nullptr;
}
float RuptureProcessor::auditionDrumSample(double t) noexcept {
    return auditionDrumsAt(t,noiseState);
}
void RuptureProcessor::renderAudition(juce::AudioBuffer<float>& buffer) noexcept {
    if(!auditionEnabled.load(std::memory_order_acquire)) return;
    auto clip=previewClip.load(std::memory_order_acquire);
    // The processBlock buffer may contain extra INPUT sidechain channels.
    // Never write audition audio into those channels when main input is mono.
    const int n=buffer.getNumSamples(), nch=juce::jmin(buffer.getNumChannels(),getMainBusNumOutputChannels());
    if(clip && !clip->left.empty()) {
        const auto len=static_cast<uint64_t>(clip->left.size());
        const double step=clip->sampleRate/juce::jmax(8000.0,audioSampleRate);
        for(int i=0;i<n;++i){
            const double readAt=std::fmod(double(auditionFrame+i)*step,double(len));
            const size_t a=static_cast<size_t>(readAt),b=(a+1)%len;
            const float blend=static_cast<float>(readAt-double(a));
            const float l=clip->left[a]+(clip->left[b]-clip->left[a])*blend;
            const float r=clip->right[a]+(clip->right[b]-clip->right[a])*blend;
            buffer.setSample(0,i,l);
            if(nch>1)buffer.setSample(1,i,r);
        }
    }else{
        for(int i=0;i<n;++i){
            const float v=auditionDrumSample(double(auditionFrame+i)/juce::jmax(8000.0,audioSampleRate));
            buffer.setSample(0,i,v);
            if(nch>1)buffer.setSample(1,i,v);
        }
    }
    auditionFrame+=static_cast<uint64_t>(n);
}
void RuptureProcessor::processBlock(juce::AudioBuffer<float>& buffer,juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int totalSamples=buffer.getNumSamples();
    if(totalSamples==0) return;
    // With a sidechain bus, the process block may contain more INPUT channels
    // than main-output channels. Only process/write the actual main bus.
    const int channels=juce::jmin(2,getMainBusNumInputChannels());
    if(channels==0) return;
    // View the OPTIONAL VST3/AU sidechain bus, never the main stereo output.
    // JUCE's returned AudioBuffer is a non-owning view of processBlock channels.
    const bool externalAvailable=getBusCount(true)>1 && getBus(true,1)->isEnabled();
    const auto keyBuffer=externalAvailable?getBusBuffer(buffer,true,1):juce::AudioBuffer<float>();
    const float* keyLeft=keyBuffer.getNumChannels()>0?keyBuffer.getReadPointer(0):nullptr;
    const float* keyRight=keyBuffer.getNumChannels()>1?keyBuffer.getReadPointer(1):keyLeft;
    renderAudition(buffer);
    // The oversampler was initialized for maxExpectedSamplesPerBlock.
    // Never resize buffers or exceed that bound on the real-time audio thread.
    // A host may still deliver larger blocks: process them in fixed-size chunks.
    const int prepared=juce::jmax(1,scratch.getNumSamples());
    for(int blockOffset=0;blockOffset<totalSamples;blockOffset+=prepared){
    const int n=juce::jmin(prepared,totalSamples-blockOffset);
    Settings s;
    s.lowPunch=(read("punchOn")>.5f?read("lowPunch"):.0f)*.01f;
    s.attackMs=read("punchAttack");s.releaseMs=read("punchRelease");
    s.bodyHoldMs=read("bodyHold");s.bodyDecayMs=read("bodyDecay");
    s.highPunch=(read("punchOn")>.5f?read("highPunch"):0.f)*.01f;
    s.body=(read("bodyOn")>.5f?read("body"):0.f)*.01f;
    s.tight=read("tight")*.01f;
    s.boost=0.f; // the tunable parametric boost is applied in AnvilModules
    s.sizzle=0.f; // v0.8: sizzle character stage in AnvilModules is authoritative
    s.heatDb=read("heat");
    s.heatMode=read("heatOn")>.5f?static_cast<int>(read("heatMode")):0;
    s.clipDriveDb=read("clipDrive");
    s.ceilingDb=read("ceiling");
    s.clipMode=static_cast<int>(read("clipMode"));
    const bool impactActive=read("impactOn")>.5f;
    // When enabled, IMPACT GUARD replaces the legacy clipper rather than
    // double-clipping a signal that has already hit the old ceiling.
    s.clipOn=(read("clipOn")>=0.5f && !impactActive)?1.0f:0.0f;
    s.width=(read("widthOn")>.5f?read("width"):100.f)*.01f;
    s.subLock=read("subLock")>=0.5f?1.0f:0.0f;
    engine.setSettings(s);
    AnvilSettings extra;
    extra.boostDb=read("boost")*.16f;extra.boostHz=read("boostFreq");extra.boostQ=read("boostQ");
    extra.boostMode=static_cast<int>(read("boostMode"));
    extra.sizzleMode=static_cast<int>(read("sizzleMode"));
    extra.sizzleAmount=read("sizzle");
    extra.parallelSizzle=read("sizzleParallel")>.5f;
    extra.hpf=read("hpf");extra.lpf=read("lpf");extra.tiltDb=read("tilt");
    extra.eqGain={read("eq1"),read("eq2"),read("eq3"),read("eq4")};
    extra.eqFreq={read("eqFreq1"),read("eqFreq2"),read("eqFreq3"),read("eqFreq4")};
    extra.air=read("air");extra.grit=read("grit");
    extra.gritStyle=read("gritReference")>.5f?2:juce::roundToInt(read("gritStyle"));
    extra.gritTexture=read("gritTexture");extra.gritRattle=read("gritRattle");
    extra.gritSubProtect=read("gritSubProtect");
    extra.gritLevelMatch=read("gritLevelMatch")>.5f;
    extra.lowBand=read("mbLow");extra.midBand=read("mbMid");extra.highBand=read("mbHigh");
    extra.threshold=read("dynThreshold");extra.ratio=read("dynRatio");
    extra.attackMs=read("dynAttack");extra.releaseMs=read("dynRelease");
    extra.filterOn=read("filterOn")>.5f;extra.eqOn=read("eqOn")>.5f;
    // The v0.9 static three-band amplitude section is deliberately bypassed;
    // Phase 02's true compressor/expander runs at host sample rate below.
    extra.multibandOn=false;extra.compOn=read("dynamicsOn")>.5f;
    extra.exciterOn=read("exciterOn")>.5f;extra.limitOn=read("limiterOn")>.5f;
    extra.boostOn=read("boostOn")>.5f;extra.sizzleOn=read("sizzleOn")>.5f;
    extra.bandSolo=0;
    advanced.setSettings(extra);
    ThreeBandDynamics::Settings mb;
    mb.enabled=read("mbOn")>.5f;
    mb.solo=juce::roundToInt(read("bandSolo"));
    mb.crossoverLowHz=read("mbXoverLow");
    mb.crossoverHighHz=read("mbXoverHigh");
    // Static parameter IDs: do not allocate temporary juce::String objects
    // on the FL Studio / AU / VST3 real-time audio callback.
    static constexpr const char* bandIDs[3][10]={
       {"mbLow", "mbLowThreshold", "mbLowRatio", "mbLowAttack", "mbLowRelease",
        "mbLowKnee", "mbLowMakeup", "mbLowMode", "mbLowEnabled", "mbLowMute"},
       {"mbMid", "mbMidThreshold", "mbMidRatio", "mbMidAttack", "mbMidRelease",
        "mbMidKnee", "mbMidMakeup", "mbMidMode", "mbMidEnabled", "mbMidMute"},
       {"mbHigh", "mbHighThreshold", "mbHighRatio", "mbHighAttack", "mbHighRelease",
        "mbHighKnee", "mbHighMakeup", "mbHighMode", "mbHighEnabled", "mbHighMute"}
    };
    for(size_t b=0;b<3;++b){
        auto& band=mb.bands[b];
        band.trimDb=read(bandIDs[b][0]);
        band.thresholdDb=read(bandIDs[b][1]);band.ratio=read(bandIDs[b][2]);
        band.attackMs=read(bandIDs[b][3]);band.releaseMs=read(bandIDs[b][4]);
        band.kneeDb=read(bandIDs[b][5]);band.makeupDb=read(bandIDs[b][6]);
        band.mode=juce::roundToInt(read(bandIDs[b][7]));
        band.enabled=read(bandIDs[b][8])>.5f;
        band.muted=read(bandIDs[b][9])>.5f;
    }
    multiband.setSettings(mb);
    inputGainSmoothed.setTargetValue(dbToGain(read("input")));
    outputGainSmoothed.setTargetValue(dbToGain(read("output")));
    const bool bypass=read("bypass") >= .5f;
    // Preserve the native MIX setting while crossfading to truly untouched dry.
    mixSmoothed.setTargetValue(read("mix")*.01f);
    bypassSmoothed.setTargetValue(bypass?1.f:0.f);
    float peakIn=0.0f,peakOut=0.0f;
    double inputEnergy=0.0;
    double dotLR=0.0,sumLL=0.0,sumRR=0.0;
    const size_t drySize=dryDelay[0].size();
    // Stage input and record delay-compensated dry signal for phase-aligned wet/dry.
    // Analyse the RAW INPUT before compression, clipping, wet/dry or bypass.
    // No allocations, file access, GUI calls, or locks on this audio thread.
    hitIQ.setSensitivity(read("hitIqSensitivity")*.01f);
    const bool analysing=read("hitIqEnabled")>.5f;
    HitIQAdaptive::Settings adaptiveSettings;
    adaptiveSettings.enabled=read("hitAdaptOn")>.5f && !bypass;
    adaptiveSettings.strength=read("hitAdaptStrength")*.01f;
    adaptiveSettings.reactionMs=read("hitAdaptReaction");
    adaptiveSettings.confidence=read("hitIqConfidence")*.01f;
    adaptiveSettings.manualKind=juce::roundToInt(read("hitAdaptOverride"));
    hitAdaptive.setSettings(adaptiveSettings);
    SubForge::Settings subSettings;
    subSettings.enabled=read("subForgeOn")>.5f && !bypass;
    subSettings.externalAvailable=externalAvailable;
    subSettings.keySource=static_cast<SubForge::KeySource>(juce::roundToInt(read("subForgeKey")));
    subSettings.focusHz=read("subForgeFreq");
    subSettings.thresholdDb=read("subForgeThreshold");
    subSettings.duckDb=read("subForgeDuck");
    subSettings.attackMs=read("subForgeAttack");
    subSettings.releaseMs=read("subForgeRelease");
    subSettings.overlap=read("subForgeOverlap")*.01f;
    subSettings.harmonics=read("subForgeHarmonics")*.01f;
    subSettings.harmonicColor=read("subForgeColor")*.01f;
    subSettings.monoSub=read("subForgeMono")>.5f;
    subForge.setSettings(subSettings);
    ImpactGuard::Settings guardSettings;
    guardSettings.enabled=impactActive && !bypass;
    guardSettings.driveDb=read("impactDrive");
    guardSettings.sustainDb=read("impactSustain");
    guardSettings.ceilingDb=read("impactCeiling");
    guardSettings.transientProtect=read("impactProtect")*.01f;
    guardSettings.attackMs=read("impactAttack");
    guardSettings.releaseMs=read("impactRelease");
    guardSettings.shape=juce::roundToInt(read("impactShape"));
    guardSettings.detectorRate=juce::roundToInt(read("impactDetector"));
    guardSettings.peakSafety=read("impactPeakSafety")>.5f;
    impactGuard.setSettings(guardSettings);
    ResonanceSurgery::Settings resonanceSettings;
    resonanceSettings.enabled=read("resonanceOn")>.5f && !bypass;
    resonanceSettings.mode=juce::roundToInt(read("resonanceMode"));
    resonanceSettings.amount=read("resonanceAmount");
    resonanceSettings.sensitivity=read("resonanceSensitivity");
    resonanceSettings.center1=read("resonanceFreq1");
    resonanceSettings.center2=read("resonanceFreq2");
    resonanceSettings.q=read("resonanceQ");
    resonanceSettings.decayMs=read("resonanceDecay");
    resonanceSettings.attackProtectMs=read("resonanceProtect");
    resonanceSettings.preserveBelowHz=read("resonanceSubSafe");
    resonanceSettings.mix=read("resonanceMix");
    resonance.setSettings(resonanceSettings);
    const bool tracking=analysing||adaptiveSettings.enabled||resonanceSettings.enabled;
    for(int i=0;i<n;++i){
        const float gain=inputGainSmoothed.getNextValue();
        const float rawL=buffer.getSample(0,blockOffset+i);
        const float rawR=channels>1?buffer.getSample(1,blockOffset+i):rawL;
        const bool completed=hitIQ.process(tracking?rawL:0.f,tracking?rawR:0.f);
        if(completed){
            if(analysing)publishHit(hitIQ.event());
            if(adaptiveSettings.enabled)hitAdaptive.onEvent(hitIQ.event());
        }
        if(hitIQ.onsetTriggered() && adaptiveSettings.enabled)
            hitAdaptive.onOnset(hitIQ.onsetLevel());
        const float l=rawL*gain;
        const float r=rawR*gain;
        peakIn=std::max({peakIn,std::abs(l),std::abs(r)});
        inputEnergy+=.5*(double(l)*double(l)+double(r)*double(r));
        float processedL=l,processedR=r;
        hitAdaptive.process(processedL,processedR);
        // Phase 05: key from the optional external bus or HIT IQ's onset flag.
        // Process pre-multiband, and leave the raw/dry path completely untouched.
        subForge.process(processedL,processedR,
            keyLeft?keyLeft[blockOffset+i]:0.f,
            keyRight?keyRight[blockOffset+i]:0.f,
            hitIQ.onsetTriggered());
        // Phase 07: protect the onset, then dynamically attenuate tonal ringing.
        // Located before multiband/oversampled nonlinear effects.
        resonance.process(processedL,processedR,hitIQ.onsetTriggered());
        scratch.setSample(0,i,processedL); scratch.setSample(1,i,processedR);
        const size_t write=(delayWrite+static_cast<size_t>(i))%drySize;
        dryDelay[0][write]=l; dryDelay[1][write]=r;
        rawDelay[0][write]=rawL; rawDelay[1][write]=rawR;
    }
    // Report actual adaptive gain to the GUI. This never changes the dry/bypass path.
    const auto adaptGains=hitAdaptive.appliedGain();
    for(size_t k=0;k<3;++k)adaptiveBandGains[k].store(adaptGains[k],std::memory_order_relaxed);
    adaptiveLastKind.store(hitAdaptive.lastClass(),std::memory_order_relaxed);
    adaptiveAcceptedCount.store(hitAdaptive.eventCount(),std::memory_order_relaxed);
    const auto resMeters=resonance.meter();
    resonanceFreq1.store(resMeters.frequency1,std::memory_order_relaxed);
    resonanceFreq2.store(resMeters.frequency2,std::memory_order_relaxed);
    resonanceConfidence1.store(resMeters.confidence1,std::memory_order_relaxed);
    resonanceConfidence2.store(resMeters.confidence2,std::memory_order_relaxed);
    resonanceReduction1.store(resMeters.reduction1Db,std::memory_order_relaxed);
    resonanceReduction2.store(resMeters.reduction2Db,std::memory_order_relaxed);
    resonanceEnergyDb.store(resMeters.energyDb,std::memory_order_relaxed);
    const auto subMeters=subForge.meter();
    subForgeReductionDb.store(subMeters.reductionDb,std::memory_order_relaxed);
    subForgeKeyDb.store(subMeters.keyDb,std::memory_order_relaxed);
    subForgeBassDb.store(subMeters.mainBassDb,std::memory_order_relaxed);
    subForgeOverlapMeter.store(subMeters.overlap,std::memory_order_relaxed);
    subForgeCorrelation.store(subMeters.phaseCorrelation,std::memory_order_relaxed);
    subForgeHarmonicsMeter.store(subMeters.harmonicLevel,std::memory_order_relaxed);
    subForgeExternalUsed.store(subMeters.externalUsed,std::memory_order_relaxed);
    // Phase 02 multiband dynamics before the nonlinear oversampled stages.
    // This retains the clipping ceiling downstream and avoids an 8x CPU cost.
    for(int i=0;i<n;++i){
        float a=scratch.getSample(0,i),b=scratch.getSample(1,i);
        multiband.process(a,b);
        scratch.setSample(0,i,a);scratch.setSample(1,i,b);
    }
    const auto mbGr=multiband.gainReductionDb();
    for(size_t k=0;k<3;++k)
        multibandGainReductionDb[k].store(mbGr[k],std::memory_order_relaxed);
    juce::dsp::AudioBlock<float> work(scratch);
    auto expanded=oversampler.processSamplesUp(work.getSubBlock(0,static_cast<size_t>(n)));
    const size_t upCount=expanded.getNumSamples();
    auto* l=expanded.getChannelPointer(0);
    auto* r=expanded.getChannelPointer(1);
    float wetSizzlePeak=0.f;
    for(size_t i=0;i<upCount;++i){
        float x=l[i],y=r[i];
        advanced.preTone(x,y);
        engine.processWithParallel(x,y,[this](float a,float b,float& dl,float& dr) noexcept {
            advanced.textureDelta(a,b,dl,dr);
        });
        wetSizzlePeak=std::max(wetSizzlePeak,advanced.sizzleWetPeak());
        advanced.post(x,y);
        // Post dynamics, in the 8x audio domain, before downsampling.
        impactGuard.process(x,y);
        l[i]=x;r[i]=y;
    }
    sizzleWetPeak.store(bypass?0.f:wetSizzlePeak*read("mix")*.01f,std::memory_order_relaxed);
    const auto guardMeter=impactGuard.meter();
    impactReductionDb.store(guardSettings.enabled?guardMeter.reductionDb:0.f,std::memory_order_relaxed);
    impactAttackMeter.store(guardSettings.enabled?guardMeter.onset:0.f,std::memory_order_relaxed);
    impactPeakIn.store(guardSettings.enabled?guardMeter.peakIn:0.f,std::memory_order_relaxed);
    impactPeakOut.store(guardSettings.enabled?guardMeter.peakOut:0.f,std::memory_order_relaxed);
    auto result=work.getSubBlock(0,static_cast<size_t>(n));
    oversampler.processSamplesDown(result);
    for(int i=0;i<n;++i){
        const auto offset=static_cast<size_t>(i);
        const size_t readIndex=(delayWrite+offset+drySize-static_cast<size_t>(delayLatency%drySize))%drySize;
        const float mix=mixSmoothed.getNextValue();
        const float output=outputGainSmoothed.getNextValue();
        const float bypassValue=bypassSmoothed.getNextValue();
        for(int c=0;c<channels;++c){
            const float wet=scratch.getSample(c,i);
            const float dry=dryDelay[c][readIndex];
            const float mixed=(wet*mix+dry*(1.0f-mix))*output;
            // Last-resort SAMPLE ceiling for the processed output; preserves
            // true unprocessed bypass.  This does not guarantee intersample
            // peaks after host D/A reconstruction, hence the guard's 0.4dB
            // oversampled safety margin and explicit estimate labelling.
            const float fullyProcessed=(guardSettings.enabled && guardSettings.peakSafety)
                 ?juce::jlimit(-impactGuard.sampleCeiling(),impactGuard.sampleCeiling(),mixed):mixed;
            const float raw=rawDelay[c][readIndex];
            // Bypass is 10ms smoothed and uses the same compensated latency.
            // Unlike the old bypass, input/output trims do not affect dry bypass.
            const float y=finiteOrZero(fullyProcessed*(1.f-bypassValue)+raw*bypassValue);
            buffer.setSample(c,blockOffset+i,y);
            if(c==0)sumLL+=double(y)*double(y);
            else if(c==1){
                const double left=double(buffer.getSample(0,blockOffset+i));
                dotLR+=left*double(y);sumRR+=double(y)*double(y);
            }
            if(c==0){
                const uint32_t pos=spectrumWrite.fetch_add(1,std::memory_order_relaxed);
                spectrumCapture[pos % spectrumSize].store(y,std::memory_order_relaxed);
            }
            peakOut=std::max(peakOut,std::abs(y));
        }
        if(guardSettings.enabled){
            truePeakMonitor.process(buffer.getSample(0,blockOffset+i),
                                    buffer.getSample(channels>1?1:0,blockOffset+i));
        }
        const uint32_t scopePos=scopeWrite.fetch_add(1,std::memory_order_relaxed)%scopeSize;
        scopeLeft[scopePos].store(buffer.getSample(0,blockOffset+i),std::memory_order_relaxed);
        scopeRight[scopePos].store(buffer.getSample(channels>1?1:0,blockOffset+i),std::memory_order_relaxed);
    }
    impactTruePeak.store(guardSettings.enabled?truePeakMonitor.peak():0.f,std::memory_order_relaxed);
    delayWrite=(delayWrite+static_cast<size_t>(n))%drySize;
    hitIqTimeSeconds.store(hitIQ.elapsedSeconds(),std::memory_order_release);
    // Deliberately hold peaks briefly; the editor performs meter decay on its timer.
    inputPeak.store(peakIn,std::memory_order_relaxed);
    outputPeak.store(peakOut,std::memory_order_relaxed);
    // Sum of squared input/output samples; no dynamic allocations or I/O.
    const float inBlockRms=monitor::rmsFromEnergy(inputEnergy,n);
    const float outBlockRms=monitor::rmsFromEnergy(sumLL+sumRR,n*channels);
    const float previousIn=inputRms.load(std::memory_order_relaxed);
    const float previousOut=outputRms.load(std::memory_order_relaxed);
    inputRms.store(.75f*previousIn+.25f*inBlockRms,std::memory_order_relaxed);
    outputRms.store(.75f*previousOut+.25f*outBlockRms,std::memory_order_relaxed);
    outputCrestDb.store(monitor::crestDb(peakOut,outBlockRms),std::memory_order_relaxed);
    gainReductionDb.store(advanced.gainReduction(),std::memory_order_relaxed);
    if(channels==2){
        const float coefficient=float(dotLR/std::sqrt(std::max(1.e-12,sumLL*sumRR)));
        stereoCorrelation.store(juce::jlimit(-1.f,1.f,coefficient),std::memory_order_relaxed);
    } else stereoCorrelation.store(1.f,std::memory_order_relaxed);
    } // end fixed-capacity host block chunk
}

void RuptureProcessor::publishHit(const HitIQ::Event& e) noexcept {
    const uint64_t number=hitSequence.load(std::memory_order_relaxed)+1;
    auto& slot=hitHistory[number%hitHistorySize];
    slot.sequence.store(0,std::memory_order_release); // mark slot invalid during overwrite
    slot.seconds.store(e.seconds,std::memory_order_relaxed);
    slot.kind.store(static_cast<int>(e.kind),std::memory_order_relaxed);
    slot.confidence.store(e.confidence,std::memory_order_relaxed);
    slot.peak.store(e.peak,std::memory_order_relaxed);
    slot.attackMs.store(e.attackMs,std::memory_order_relaxed);
    slot.decayMs.store(e.decayMs,std::memory_order_relaxed);
    slot.interOnsetMs.store(e.interOnsetMs,std::memory_order_relaxed);
    for(size_t j=0;j<3;++j)slot.bands[j].store(e.bands[j],std::memory_order_relaxed);
    slot.sequence.store(number,std::memory_order_release);
    hitSequence.store(number,std::memory_order_release);
}
bool RuptureProcessor::readHit(uint64_t number,HitIQ::Event& e) const noexcept {
    const uint64_t latest=hitSequence.load(std::memory_order_acquire);
    if(!number||number>latest||latest-number>=hitHistorySize)return false;
    const auto& slot=hitHistory[number%hitHistorySize];
    if(slot.sequence.load(std::memory_order_acquire)!=number)return false;
    e.seconds=slot.seconds.load(std::memory_order_relaxed);
    e.kind=static_cast<HitIQ::Kind>(slot.kind.load(std::memory_order_relaxed));
    e.confidence=slot.confidence.load(std::memory_order_relaxed);
    e.peak=slot.peak.load(std::memory_order_relaxed);
    e.attackMs=slot.attackMs.load(std::memory_order_relaxed);
    e.decayMs=slot.decayMs.load(std::memory_order_relaxed);
    e.interOnsetMs=slot.interOnsetMs.load(std::memory_order_relaxed);
    for(size_t j=0;j<3;++j)e.bands[j]=slot.bands[j].load(std::memory_order_relaxed);
    return slot.sequence.load(std::memory_order_acquire)==number;
}

void RuptureProcessor::getStateInformation(juce::MemoryBlock& data){
    juce::MemoryOutputStream out(data,true);
    state.copyState().writeToStream(out);
}
void RuptureProcessor::setStateInformation(const void* data,int size) {
    auto tree=juce::ValueTree::readFromData(data,static_cast<size_t>(size));
    if(tree.isValid()){
        const bool missingParallel=!tree.getChildWithProperty("id","sizzleParallel").isValid();
        state.replaceState(tree);
        // Old sessions acquire the repaired engine by default; the optional
        // legacy and 808 GRIT switches remain available for sound recall.
        if(missingParallel)if(auto* param=state.getParameter("sizzleParallel"))
            param->setValueNotifyingHost(param->convertTo0to1(1.f));
    }
}
void RuptureProcessor::loadFactoryPreset(int index) {
    if(index<0||index>=int(factoryPresets.size()))return;
    const auto& p=factoryPresets[size_t(index)];
    state.state.setProperty("presetName",juce::String(p.name),nullptr);
    auto assign=[this](const char* id,float value){
        if(auto* param=state.getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(value));
    };
    assign("input",0);assign("mix",100);assign("lowPunch",p.lowPunch);
    assign("highPunch",p.highPunch);assign("body",p.body);assign("tight",p.tight);
    assign("boost",p.boost);assign("sizzle",p.sizzle);assign("heat",p.heat);
    assign("clipDrive",p.clipDrive);assign("ceiling",p.ceiling);assign("width",p.width);
    assign("output",p.output);assign("heatMode",float(p.heatMode));
    assign("clipMode",float(p.clipMode));assign("subLock",p.subLock?1.0f:0.0f);
    assign("clipOn",1);assign("bypass",0);
    assign("boostMode",0);assign("sizzleMode",0);
    assign("impactOn",0.f); // Factory presets retain pre-Phase-06 audio by default.
    assign("resonanceOn",0.f); // Phase 07 opt-in, no change to legacy presets.
    // New modules return to known states when recalling one of the original twelve presets.
    assign("punchOn",1);assign("bodyOn",1);assign("boostOn",1);
    assign("heatOn",1);assign("sizzleOn",1);assign("widthOn",1);
    assign("filterOn",1);assign("eqOn",1);assign("mbOn",1);
    assign("dynamicsOn",1);assign("exciterOn",0);assign("limiterOn",0);
    assign("bandSolo",0);
    assign("punchAttack",1.2f);assign("punchRelease",78.f);
    assign("bodyHold",120.f);assign("bodyDecay",412.f);
    assign("boostFreq",56.f);assign("boostQ",.72f);
    // Presets 01-12 retain their historical values. The two added 808
    // presets demonstrate the new GRIT characters immediately.
    const bool clean808=index==12, trunk808=index==13;
    assign("air",trunk808?35.f:(clean808?28.f:24.f));
    assign("grit",trunk808?72.f:(clean808?58.f:18.f));
    assign("gritStyle",trunk808?1.f:0.f);
    assign("gritReference",0.f);
    assign("sizzleParallel",1.f);
    assign("gritTexture",trunk808?74.f:(clean808?55.f:45.f));
    assign("gritRattle",trunk808?82.f:40.f);
    assign("gritSubProtect",trunk808?105.f:(clean808?120.f:160.f));
    assign("gritLevelMatch",1.f);
    assign("hpf",20.f);assign("lpf",20000.f);assign("tilt",0.f);
    assign("mbXoverLow",150.f);assign("mbXoverHigh",4000.f);
    const char* mbNames[]={"mbLow","mbMid","mbHigh"};
    for(const auto* prefix:mbNames){
        const juce::String id(prefix);
        auto reset=[&](const char* suffix,float value){
            const auto key=id+suffix;
            assign(key.toRawUTF8(),value);
        };
        reset("Threshold",-20.f);reset("Ratio",2.f);reset("Attack",12.f);
        reset("Release",100.f);reset("Knee",6.f);reset("Makeup",0.f);
        reset("Mode",0.f);reset("Enabled",1.f);reset("Mute",0.f);
        assign(prefix,0.f);
    }
    assign("eq1",3.f);assign("eq2",-2.f);assign("eq3",2.5f);assign("eq4",3.f);
    assign("eqFreq1",60.f);assign("eqFreq2",250.f);
    assign("eqFreq3",2500.f);assign("eqFreq4",10000.f);
    assign("dynThreshold",-12.f);assign("dynRatio",4.f);
    assign("dynAttack",10.f);assign("dynRelease",120.f);
    assign("mbOn",1.f);assign("bandSolo",0.f);
    // Reference preset isolates Sizzle from the rest of the chain, so the
    // user hears the new algorithm rather than a combination of processors.
    if(index>=14){
        for(const char* id:{"punchOn","bodyOn","boostOn","heatOn","clipOn","widthOn","filterOn","eqOn","mbOn","dynamicsOn","exciterOn","limiterOn","hitAdaptOn","subForgeOn","impactOn","resonanceOn","subLock"}) assign(id,0.f);
        assign("input",0.f);assign("output",-3.f);assign("mix",100.f);assign("tight",0.f);
        assign("sizzleOn",1.f);assign("sizzleMode",0.f);assign("gritReference",1.f);
        assign("sizzle",100.f);assign("grit",100.f);assign("gritTexture",65.f);
        assign("gritRattle",65.f);assign("air",45.f);assign("gritSubProtect",70.f);
        if(index>=15){
            assign("gritReference",0.f);assign("sizzleParallel",1.f);
            assign("sizzleMode",float(index-15));assign("sizzle",100.f);
            assign("grit",85.f);assign("gritTexture",65.f);assign("gritRattle",70.f);
            assign("gritSubProtect",index==15?90.f:160.f);assign("air",45.f);assign("output",-6.f);
        }
    }
    // Preserve HIT IQ detection/adaptive settings across factory preset loads.
    // The adaptive processor is OFF by default, so original patches remain unchanged.
}

juce::AudioProcessorEditor* RuptureProcessor::createEditor(){return new RuptureEditor(*this);}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new ocr::rupture::RuptureProcessor();}
