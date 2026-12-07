"""Phase 05 host/DSP/source wiring tests. Native JUCE compile remains separate."""
from pathlib import Path
import re
import unittest
ROOT=Path(__file__).resolve().parents[1]
P=(ROOT/'src/PluginProcessor.cpp').read_text()
H=(ROOT/'src/PluginProcessor.h').read_text()
E=(ROOT/'src/PluginEditor.cpp').read_text()
EH=(ROOT/'src/PluginEditor.h').read_text()
D=(ROOT/'src/dsp/SubForge.h').read_text()
C=(ROOT/'CMakeLists.txt').read_text()
class SubForgePhase05(unittest.TestCase):
    def test_portable_engine_and_test_registered(self):
        self.assertIn('class SubForge final',D)
        self.assertIn('src/dsp/SubForge.h',C)
        self.assertIn('tests/test_sub_forge_phase5.cpp',C)
        self.assertIn('AnvilSubForgeTests',(ROOT/'scripts/build_mac.sh').read_text())
    def test_real_optional_input_bus_and_host_layout(self):
        self.assertIn('.withInput("Sidechain",juce::AudioChannelSet::stereo(),false)',P)
        self.assertIn('layout.getChannelSet(true,1)',P)
        self.assertIn('getBusBuffer(buffer,true,1)',P)
        self.assertIn('getBus(true,1)->isEnabled()',P)
        self.assertIn('getMainBusNumInputChannels()',P)
        self.assertIn('getMainBusNumOutputChannels()',P)
        self.assertNotIn('const int channels=juce::jmin(2,buffer.getNumChannels());',P)
    def test_new_ids_defaults_are_opt_in(self):
        self.assertIn('boolean("subForgeOn", "SUB FORGE Enable", false)',P)
        for name in ('subForgeKey','subForgeFreq','subForgeThreshold','subForgeDuck','subForgeAttack',
                     'subForgeRelease','subForgeOverlap','subForgeHarmonics','subForgeColor','subForgeMono'):
            self.assertIn('"'+name+'"',P)
            self.assertIn('"'+name+'"',E)
        self.assertNotIn('assign("subForgeOn"',P)
    def test_stage_ordering_and_original_bypass(self):
        path=P.split('void RuptureProcessor::processBlock(',1)[1].split('void RuptureProcessor::publishHit(',1)[0]
        self.assertLess(path.index('hitAdaptive.process(processedL,processedR)'),path.index('subForge.process(processedL,processedR'))
        self.assertLess(path.index('subForge.process(processedL,processedR'),path.index('multiband.process(a,b)'))
        self.assertLess(path.index('subForge.process(processedL,processedR'),path.index('oversampler.processSamplesUp('))
        self.assertIn('rawDelay[0][write]=rawL; rawDelay[1][write]=rawR;',path)
        self.assertIn('fullyProcessed*(1.f-bypassValue)+raw*bypassValue',path)
        self.assertIn('read("subForgeOn")>.5f && !bypass',path)
    def test_real_ui_and_meter_backing(self):
        self.assertIn('class SubForgeOverlay final',E)
        self.assertIn('std::unique_ptr<SubForgeOverlay> subForgeOverlay',EH)
        self.assertIn('Workspace::subForge',E)
        self.assertIn('"SUB FORGE"',E)
        self.assertIn('showSubForgeEditor()',E)
        self.assertIn('subForgeOverlay->setBounds(',E)
        self.assertIn('APVTS::ComboBoxAttachment>(processor.state,"subForgeKey"',E)
        self.assertIn('APVTS::ButtonAttachment>(processor.state,"subForgeOn"',E)
        for meter in ('subForgeReductionDb','subForgeKeyDb','subForgeBassDb',
                      'subForgeOverlapMeter','subForgeCorrelation','subForgeHarmonicsMeter'):
            self.assertIn(meter,H)
            self.assertIn(meter+'.load(std::memory_order_relaxed)',P)
        self.assertIn('processor.readSubForgeTelemetry()',E)
    def test_no_sample_loop_transcendentals_and_heap_allocs(self):
        func=D.split('void process(float& left',1)[1].split('    Meter meter()',1)[0]
        self.assertNotIn('std::pow(',func)
        self.assertNotIn('std::log10(',func)
        self.assertNotIn('new ',func)
        stage=P.split('void RuptureProcessor::processBlock(',1)[1].split('void RuptureProcessor::publishHit(',1)[0]
        self.assertNotIn('scratch.setSize(',stage)
        self.assertNotIn('juce::String(',stage)
    def test_cross_platform_release_version(self):
        self.assertIn('VERSION 0.17.7',C)
        for path in ('gui_builder.py','mac_cloud_builder.py'):
            self.assertIn("VERSION = '0.17.7'",(ROOT/path).read_text())
        self.assertIn('VERSION="0.17.7"',(ROOT/'scripts/build_mac.sh').read_text())
        self.assertIn('v0.17.7',(ROOT/'.github/workflows/mac-cloud.yml').read_text())
if __name__=='__main__':unittest.main()
