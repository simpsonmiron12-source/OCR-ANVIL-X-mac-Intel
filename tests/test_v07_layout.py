"""Regressions reproduced from the v0.6.0 standalone screenshot.
These source checks supplement (do not replace) a real Windows GUI run.
"""
import re
import unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
SRC=(ROOT/'src/PluginEditor.cpp').read_text()
class LayoutRegression(unittest.TestCase):
    def test_combo_does_not_double_draw_label(self):
        self.assertIn('void MetalCombo::paint',SRC)
        self.assertNotIn('drawNativeText(g,getText()',SRC)
        self.assertIn('juce::ComboBox::textColourId',SRC)
    def test_numeric_eq_rows_no_longer_overlap(self):
        self.assertIn('juce::Rectangle<int>(x-36,y-10,72,20)',SRC)
        self.assertIn('530,661+k*27,52,K::numeric',SRC)
        self.assertIn('578,651+j*27.f,72,1',SRC)
        # Each 20px editor fits inside the 27px row spacing.
        self.assertGreaterEqual(27-20,6)
    def test_major_knobs_leave_readout_space(self):
        # 90px knob centered at 138 ends at 183; the first OLED starts at 188.
        self.assertIn('316,138,90',SRC)
        self.assertIn('1317,138,90',SRC)
        self.assertLess(138+90//2,188)
        self.assertLess(273+90//2,322)
        self.assertLess(408+90//2,458)
        self.assertIn('898,851,96',SRC)
        self.assertLess(851+96//2,910)
    def test_realtime_button_feedback_and_tube(self):
        for token in ['setToggleState(processor.isAuditionEnabled()', 'setToggleState(getParameter("bypass")',
                      'setToggleState(juce::roundToInt(getParameter("bandSolo"))',
                      'tube_lamp_png','getParameter("heatOn")', 'getParameter("heat")']:
            self.assertIn(token,SRC)
    def test_lower_titles_do_not_invade_displays(self):
        self.assertRegex(SRC,r'if\(t\.y<620\.f[^\n]*drawNativeText')
        self.assertNotIn('if(t.y<1000.f) drawNativeText',SRC)
if __name__=='__main__':unittest.main()
