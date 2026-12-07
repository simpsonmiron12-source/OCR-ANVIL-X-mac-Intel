"""v0.8 static assertions: source/asset audit, not a substitute for JUCE rendering."""
import unittest, re
from pathlib import Path
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
EDITOR=(ROOT/'src/PluginEditor.cpp').read_text()
PROC=(ROOT/'src/PluginProcessor.cpp').read_text()
DSP=(ROOT/'src/dsp/AnvilModules.h').read_text()
class V08Regression(unittest.TestCase):
    def test_automation(self):
        for name in ('boostMode','sizzleMode','tilt'):
            self.assertRegex(PROC,rf'\b(?:choice|f)\("{name}"')
            self.assertIn(f'"{name}"',EDITOR)
            self.assertIn(f'read("{name}")',PROC)
        self.assertIn('addCombo("sizzleMode",{"GRIT","CRUSH","EXCITER"}',EDITOR)
        self.assertIn('addCombo("boostMode",{"KICK 1","KICK 2","SNARE","RESONATOR"}',EDITOR)
    def test_needle_sweep_and_minimum(self):
        self.assertIn('const float start=PI*1.25f, span=PI*1.50f;',EDITOR)
        self.assertIn('const float angle=start+span*f;',EDITOR)
        self.assertIn('tick==0',EDITOR)
        self.assertIn('getValue()',EDITOR)
        self.assertIn('setDoubleClickReturnValue',EDITOR)
    def test_recessed_grille(self):
        for side in ('left','right'):
            with Image.open(ROOT/'Assets/Procedural'/f'mesh_{side}.png') as im:
                alpha=im.convert('RGBA').getchannel('A')
                self.assertEqual(alpha.getextrema()[1],255)
                self.assertLess(alpha.getextrema()[0],100)
        self.assertIn('grille(grilleL',EDITOR)
        self.assertIn('juce::ColourGradient',EDITOR)
        self.assertIn('const float energy=juce::jlimit(0.f,1.f,reactorLevel)',EDITOR)
    def test_sizzle_real_dsp(self):
        for expected in ('crushHeld','crushCounter','sizzleMode','sizzleAmount','exciterDrive','gritDrive','boxDip'):
            self.assertIn(expected,DSP)
        self.assertIn('s.sizzle=0.f;',PROC) # no hidden double-processing
    def test_no_screenshot_flattening(self):
        self.assertNotIn('anvil_x_reference',EDITOR)
        self.assertNotIn('Assets/UI/',(ROOT/'CMakeLists.txt').read_text())
if __name__=='__main__':unittest.main()
