"""Source-level checks for the things visible in FL Studio screenshot.
Not an end-to-end native JUCE rendering or signal-chain test.
"""
import re
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
ED=(ROOT/'src/PluginEditor.cpp').read_text()
EH=(ROOT/'src/PluginEditor.h').read_text()
PR=(ROOT/'src/PluginProcessor.cpp').read_text()
AN=(ROOT/'src/dsp/AnvilModules.h').read_text()
RU=(ROOT/'src/dsp/RuptureEngine.h').read_text()

class V09(unittest.TestCase):
    def test_xy_eq_nodes_are_real_controls(self):
        for needle in ('InteractiveEqGraph::mouseDown','InteractiveEqGraph::mouseDrag',
                       'InteractiveEqGraph::setNode','beginChangeGesture()',
                       'setValueNotifyingHost','eqGraph->setBounds','eqGraph->repaint'):
            self.assertIn(needle,ED)
        self.assertIn('std::unique_ptr<InteractiveEqGraph> eqGraph',EH)
        self.assertNotIn('K::node);',ED) # no static fake dots on top of the real EQ
    def test_presets_enable_processing_modules(self):
        for flag in ('filterOn','eqOn','mbOn','dynamicsOn'):
            self.assertIn(f'assign("{flag}",1)',PR)
            self.assertIn(f'read("{flag}")',PR)
    def test_sizzle_decimator_matches_oversampled_path(self):
        self.assertIn('sampleRate/holdRate',AN)
        self.assertIn('harmonicEvenState',AN)
        self.assertIn('crushHeld',AN)
        self.assertIn('harmonicState',AN)
    def test_mono_width(self):
        self.assertIn('stereoized',RU)
        self.assertIn('sideDelay',RU)
    def test_idle_reactor_and_brand(self):
        self.assertIn('const float level=juce::jlimit(.24f',ED)
        self.assertIn('A U D I O',ED)
        self.assertIn('tracer.startNewSubPath',ED)
        self.assertNotIn('drawNativeText(g,"P L U G I N S"',ED)
    def test_no_bitmap_screenshot(self):
        self.assertNotIn('Assets/UI/',(ROOT/'CMakeLists.txt').read_text())
        self.assertIn('mesh_left_png',ED)
        self.assertIn('reactor_hero_png',ED)
if __name__=='__main__':unittest.main()
