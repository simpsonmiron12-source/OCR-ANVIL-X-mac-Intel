"""Phase 03 native code integration checks (not a JUCE runtime substitute)."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
DSP=(ROOT/'src/dsp/HitIQ.h').read_text()
PROCESSOR=(ROOT/'src/PluginProcessor.cpp').read_text()
PROCESSOR_H=(ROOT/'src/PluginProcessor.h').read_text()
EDITOR=(ROOT/'src/PluginEditor.cpp').read_text()
EDITOR_H=(ROOT/'src/PluginEditor.h').read_text()
CMAKE=(ROOT/'CMakeLists.txt').read_text()
class HitIQPhase03(unittest.TestCase):
    def test_source_and_portable_executable(self):
        self.assertIn('src/dsp/HitIQ.h',CMAKE)
        self.assertIn('tests/test_hit_iq_phase3.cpp',CMAKE)
        self.assertIn('struct Event',DSP)
        self.assertIn('std::array<double,3> bandEnergy',DSP)
        self.assertIn('interOnsetMs',DSP)
    def test_real_audio_before_fx(self):
        stage=PROCESSOR.split('void RuptureProcessor::processBlock(',1)[1]
        self.assertLess(stage.index('hitIQ.process('),stage.index('multiband.process(a,b)'))
        self.assertLess(stage.index('hitIQ.process('),stage.index('oversampler.processSamplesUp('))
        self.assertIn('hitIQ.process(tracking?rawL:0.f,tracking?rawR:0.f)',stage)
        self.assertIn('publishHit(hitIQ.event())',stage)
    def test_analysis_only_and_bypass_unaffected(self):
        self.assertIn('layout.add(boolean("hitIqEnabled"',PROCESSOR)
        self.assertIn('layout.add(f("hitIqSensitivity"',PROCESSOR)
        self.assertIn('layout.add(f("hitIqConfidence"',PROCESSOR)
        self.assertIn('rawDelay[c][readIndex]',PROCESSOR)
        self.assertIn('fullyProcessed*(1.f-bypassValue)+raw*bypassValue',PROCESSOR)
        self.assertNotIn('assign("hitIqEnabled"',PROCESSOR) # loading old banks preserves user preference
    def test_no_audio_thread_heap_allocations(self):
        stage=PROCESSOR.split('void RuptureProcessor::processBlock(',1)[1].split('void RuptureProcessor::publishHit(',1)[0]
        self.assertNotIn('new ',stage)
        self.assertNotIn('scratch.setSize(',stage)
        self.assertIn('std::atomic<uint64_t> hitSequence',PROCESSOR_H)
        self.assertIn('slot.sequence.store(number,std::memory_order_release)',PROCESSOR)
        self.assertIn('hitHistorySize=128',PROCESSOR_H)
    def test_real_native_overlay(self):
        self.assertIn('class HitIQOverlay final : public juce::Component',EDITOR)
        self.assertIn('APVTS::SliderAttachment',EDITOR)
        self.assertIn('hitIqSensitivity',EDITOR)
        self.assertIn('hitIqConfidence',EDITOR)
        self.assertIn('readHit(last-uint64_t(a),e)',EDITOR)
        self.assertIn('Workspace::hitIQ',EDITOR)
        self.assertIn('"HIT IQ"',EDITOR)
        self.assertIn('menu.addItem(9,"Open HIT IQ event radar...")',EDITOR)
        self.assertIn('if(hitOverlay)hitOverlay->setBounds(',EDITOR)
        self.assertIn('std::unique_ptr<HitIQOverlay> hitOverlay',EDITOR_H)
    def test_versions(self):
        self.assertIn('VERSION 0.17.7',CMAKE)
        self.assertIn("VERSION = '0.17.7'",(ROOT/'gui_builder.py').read_text())
        self.assertIn("VERSION = '0.17.7'",(ROOT/'mac_cloud_builder.py').read_text())
if __name__=='__main__':unittest.main()
