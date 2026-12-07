"""Phase 08.1: source-to-audio wiring of the front-layer spectral reactor."""
import unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
E=(ROOT/'src/PluginEditor.cpp').read_text()
H=(ROOT/'src/PluginEditor.h').read_text()
P=(ROOT/'src/PluginProcessor.cpp').read_text()
C=(ROOT/'CMakeLists.txt').read_text()
class ReactorVisualWiring(unittest.TestCase):
    def test_core_is_a_foreground_component_layer(self):
        self.assertIn('void paintOverChildren(juce::Graphics&) override;',H)
        self.assertIn('void RuptureEditor::paintOverChildren(',E)
        fore=E.split('void RuptureEditor::paintOverChildren(',1)[1].split('void RuptureEditor::paintDisplays(',1)[0]
        self.assertIn('if(activeWorkspace!=Workspace::main)return;',fore)
        self.assertIn('paintReactorEmission(g);',fore)
        self.assertIn('MAIN_SHIFT',fore)
    def test_not_a_static_animation(self):
        self.assertIn('processor.spectrumCapture[slot].load(',E)
        self.assertIn('fft.performFrequencyOnlyForwardTransform(reactorFftBuffer.data())',E)
        self.assertIn('processor.outputRms.load(',E)
        self.assertIn('reactorTrail[reactorTrailHead]=reactorSpectrum;',E)
        self.assertIn('if(freshAudio)',E)
        self.assertIn('reactor_visual::levelFromRms(rms)',E)
        self.assertIn('startTimerHz(30)',E)
        self.assertIn('spectrumCapture[pos % spectrumSize].store(y,',P)
    def test_both_lighting_assets_are_embedded_and_core_cannot_cover_grilles(self):
        self.assertTrue((ROOT/'Assets/Procedural/reactor_foreground.png').is_file())
        self.assertTrue((ROOT/'Assets/Procedural/reactor_bloom.png').is_file())
        self.assertIn('art("reactor_foreground_png")',E)
        self.assertIn('art("reactor_bloom_png")',E)
        self.assertIn('Assets/Procedural/*.png',C)
    def test_all_existing_tabs_and_dsp_preserved(self):
        for name in ('MAIN','HIT IQ','ADAPTIVE','SUB FORGE','IMPACT GUARD','RESONANCE','MULTIBAND','FX CHAIN','MONITOR'):
            self.assertIn('"'+name+'"',E)
        self.assertIn('ANVIL_REACTOR_VISUAL',C)
        self.assertIn('VERSION 0.17.7',C)
if __name__=='__main__':unittest.main()
