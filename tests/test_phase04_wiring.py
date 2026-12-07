"""Static integration regressions; NOT a substitute for a native JUCE build."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
DSP=(ROOT/'src/dsp/HitIQAdaptive.h').read_text()
HIT=(ROOT/'src/dsp/HitIQ.h').read_text()
CPP=(ROOT/'src/PluginProcessor.cpp').read_text()
H=(ROOT/'src/PluginProcessor.h').read_text()
GUI=(ROOT/'src/PluginEditor.cpp').read_text()
GUI_H=(ROOT/'src/PluginEditor.h').read_text()
CMAKE=(ROOT/'CMakeLists.txt').read_text()
class HitIQPhase04(unittest.TestCase):
    def test_standalone_dsp_module(self):
        self.assertIn('src/dsp/HitIQAdaptive.h',CMAKE)
        self.assertIn('tests/test_hit_iq_phase4.cpp',CMAKE)
        self.assertIn('class HitIQAdaptive final',DSP)
        self.assertIn('void onOnset(',DSP)
        self.assertIn('void onEvent(',DSP)
        self.assertIn('void process(float& left,float& right)',DSP)
    def test_early_onset_and_confirmed_hit(self):
        self.assertIn('onsetTriggered() const noexcept',HIT)
        self.assertIn('hitAdaptive.onOnset(hitIQ.onsetLevel())',CPP)
        self.assertIn('hitAdaptive.onEvent(hitIQ.event())',CPP)
        self.assertIn('hitIQ.process(tracking?rawL:0.f,tracking?rawR:0.f)',CPP)
    def test_dry_bypass_and_pre_fx_location(self):
        stage=CPP.split('void RuptureProcessor::processBlock(',1)[1].split('void RuptureProcessor::publishHit(',1)[0]
        self.assertLess(stage.index('hitAdaptive.process(processedL,processedR)'),stage.index('multiband.process(a,b)'))
        self.assertLess(stage.index('hitAdaptive.process(processedL,processedR)'),stage.index('oversampler.processSamplesUp('))
        self.assertIn('dryDelay[0][write]=l; dryDelay[1][write]=r;',stage)
        self.assertIn('fullyProcessed*(1.f-bypassValue)+raw*bypassValue',stage)
        self.assertIn('read("hitAdaptOn")>.5f && !bypass',stage)
    def test_controls_are_host_automatable_and_opt_in(self):
        self.assertIn('boolean("hitAdaptOn", "HIT IQ Adaptive Enable", false)',CPP)
        for id in ['hitAdaptStrength','hitAdaptReaction','hitAdaptOverride']:
            self.assertIn('"'+id+'"',CPP)
            self.assertIn('"'+id+'"',GUI)
        self.assertNotIn('assign("hitAdaptOn"',CPP)
        self.assertIn('void onEvent(',DSP)
        self.assertIn('if(!active())return;',DSP)
    def test_ui_page_openable_and_meters_real(self):
        self.assertIn('class HitIQAdaptiveOverlay final',GUI)
        self.assertIn('showAdaptiveEditor()',GUI)
        self.assertIn('menu.addItem(10,"Open HIT IQ adaptive processing...")',GUI)
        self.assertIn('std::unique_ptr<HitIQAdaptiveOverlay> adaptiveOverlay;',GUI_H)
        self.assertIn('adaptiveBandGains[size_t(i)].load(',GUI)
        self.assertIn('if(adaptiveOverlay)adaptiveOverlay->setBounds(',GUI)
    def test_rt_safety(self):
        stage=CPP.split('void RuptureProcessor::processBlock(',1)[1].split('void RuptureProcessor::publishHit(',1)[0]
        self.assertNotIn('scratch.setSize(',stage)
        self.assertNotIn('new ',stage)
        self.assertNotIn('juce::String(',stage)
        self.assertIn('std::array<std::atomic<float>,3> adaptiveBandGains',H)
    def test_version_distribution(self):
        self.assertIn('VERSION 0.17.7',CMAKE)
        for filename in ['gui_builder.py','mac_cloud_builder.py']:
            self.assertIn("VERSION = '0.17.7'",(ROOT/filename).read_text())
        self.assertIn('AnvilHitAdaptiveTests',(ROOT/'scripts/build_mac.sh').read_text())
        self.assertIn('0.17.7',(ROOT/'.github/workflows/mac-cloud.yml').read_text())
if __name__=='__main__':unittest.main()
