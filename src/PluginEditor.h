#pragma once
#include "PluginProcessor.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <functional>
#include <memory>
#include <set>
#include <vector>

namespace ocr::rupture {

// Every pixel of these independent controls comes from the procedural art pack
// or is painted in real time by JUCE. The screenshot is never loaded.
class MetalKnob final : public juce::Slider {
public:
    enum class Style { large, medium, small, node, numeric };
    MetalKnob(Style style,juce::Image face);
    void paint(juce::Graphics&) override;
private:
    Style style;
    juce::Image face;
};
class MetalToggle final : public juce::ToggleButton {
public:
    MetalToggle(juce::Image on,juce::Image off,juce::String caption={},
                juce::Image idle={},juce::Image pressed={});
    void paintButton(juce::Graphics&,bool,bool) override;
private:
    juce::Image onImage,offImage,idle,pressed;
    juce::String caption;
};
class MetalButton final : public juce::TextButton {
public:
    MetalButton(juce::String label,juce::Image idle,juce::Image pressed);
    void paintButton(juce::Graphics&,bool,bool) override;
private:
    juce::Image idle,pressed;
};
class MetalCombo final : public juce::ComboBox {
public:
    void paint(juce::Graphics&) override;
};

// Transparent two-axis EQ control: four independent draggable gain/frequency nodes.
// Only uses the public JUCE parameter API; host automation receives gestures.
class InteractiveEqGraph final : public juce::Component {
public:
    explicit InteractiveEqGraph(juce::AudioProcessorValueTreeState&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
private:
    juce::AudioProcessorValueTreeState& state;
    int dragging=-1;
    void setNode(int index,juce::Point<float> position);
    juce::Point<float> getNode(int index) const;
    juce::RangedAudioParameter* parameter(const juce::String&) const;
};

class MultibandOverlay;
class HitIQOverlay;
class HitIQAdaptiveOverlay;
class SubForgeOverlay;
class ImpactGuardOverlay;
class ResonanceOverlay;
class FXChainWorkspace;
class MonitorWorkspace;
class GritLabWorkspace;
class RuptureEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit RuptureEditor(RuptureProcessor&);
    ~RuptureEditor() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override; // illuminated reactor above the UI layer
    void resized() override;
private:
    using APVTS=juce::AudioProcessorValueTreeState;
    struct Tile { juce::Rectangle<int> coords; juce::Image image; };
    struct Knob {
        juce::String id,name;
        juce::Rectangle<int> bounds;
        std::unique_ptr<MetalKnob> view;
        std::unique_ptr<APVTS::SliderAttachment> attachment;
    };
    struct Toggle {
        juce::String id;
        juce::Rectangle<int> bounds;
        std::unique_ptr<MetalToggle> view;
        std::unique_ptr<APVTS::ButtonAttachment> attachment;
    };
    struct Combo {
        juce::Rectangle<int> bounds;
        std::unique_ptr<MetalCombo> view;
        std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
    };
    struct Action {
        juce::Rectangle<int> bounds;
        std::unique_ptr<MetalButton> view;
    };
    void addPanel(juce::String file,juce::Rectangle<int> rect);
    void addKnob(const char* id,const char* name,int x,int y,int diameter,MetalKnob::Style style);
    void addToggle(const char* id,juce::Rectangle<int> rect,juce::String caption={});
    void addCombo(const char* id,juce::StringArray names,juce::Rectangle<int> rect);
    void addButton(juce::String name,juce::Rectangle<int> rect,std::function<void()> callback);
    void initPresets();
    void savePatch();
    void openPatch();
    void openAuditionFile();
    void showMenu();
    void setMessage(juce::String);
    void paintHeadings(juce::Graphics&, bool header);
    void paintReadouts(juce::Graphics&);
    void paintDisplays(juce::Graphics&);
    void paintMeters(juce::Graphics&);
    void paintReactor(juce::Graphics&);
    void paintReactorEmission(juce::Graphics&);
    void paintWorkspaceBackdrop(juce::Graphics&);
    enum class Workspace { main, hitIQ, adaptive, subForge, impact, resonance, multiband, fxChain, monitor, gritLab };
    void selectWorkspace(Workspace page);
    void timerCallback() override;
    void putParameter(const char*,float);
    float getParameter(const char*) const;
    static juce::Rectangle<int> scaled(juce::Rectangle<int>,float,float);
    RuptureProcessor& processor;
    std::vector<Tile> panels;
    std::vector<Knob> knobs;
    std::vector<Toggle> toggles;
    std::vector<Combo> combos;
    std::vector<Action> actions;
    juce::Image reactor;
    std::unique_ptr<InteractiveEqGraph> eqGraph;
    std::unique_ptr<MultibandOverlay> mbOverlay;
    std::unique_ptr<HitIQOverlay> hitOverlay;
    std::unique_ptr<HitIQAdaptiveOverlay> adaptiveOverlay;
    std::unique_ptr<SubForgeOverlay> subForgeOverlay;
    std::unique_ptr<ImpactGuardOverlay> impactOverlay;
    std::unique_ptr<ResonanceOverlay> resonanceOverlay;
    std::unique_ptr<FXChainWorkspace> fxChainWorkspace;
    std::unique_ptr<MonitorWorkspace> monitorWorkspace;
    std::unique_ptr<GritLabWorkspace> gritLabWorkspace;
    std::array<std::unique_ptr<MetalButton>,10> workspaceTabs;
    Workspace activeWorkspace=Workspace::main;
    void showHitIQEditor();
    void showAdaptiveEditor();
    void showMultibandEditor();
    void showSubForgeEditor();
    void showImpactGuardEditor();
    void showResonanceEditor();
    juce::dsp::FFT fft{11};
    std::unique_ptr<MetalCombo> presetList;
    std::unique_ptr<juce::FileChooser> chooser;
    std::set<int> starred;
    juce::String currentTitle="808 CRUSH";
    juce::String status;
    uint32_t statusChanged=0;
    int currentPreset=3;
    float peakIn=0,peakOut=0;
    // Real output FFT telemetry. All analysis runs at GUI timer rate, never on
    // the real-time audio thread; no extra DSP latency or host parameters.
    static constexpr size_t reactorBins=48, reactorTrailFrames=9;
    std::array<float,4096> reactorFftBuffer{};
    std::array<float,reactorBins> reactorSpectrum{};
    std::array<std::array<float,reactorBins>,reactorTrailFrames> reactorTrail{};
    size_t reactorTrailHead=0;
    uint32_t lastReactorWrite=0;
    float reactorLevel=0.f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RuptureEditor)
};
} // namespace ocr::rupture
