"""Source integration contract checks; these do not replace native JUCE builds."""
import pathlib, re, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
PROCESSOR=(ROOT/'src/PluginProcessor.cpp').read_text()
EDITOR=(ROOT/'src/PluginEditor.cpp').read_text()
HEADER=(ROOT/'src/PluginProcessor.h').read_text()
ENGINE=(ROOT/'src/dsp/ThreeBandDynamics.h').read_text()
class Phase12Wiring(unittest.TestCase):
    def test_no_audio_thread_reallocation(self):
        fn=PROCESSOR.split('void RuptureProcessor::processBlock(',1)[1].split('void RuptureProcessor::getStateInformation',1)[0]
        self.assertNotIn('scratch.setSize(',fn)
        self.assertIn('blockOffset+=prepared',fn)
        self.assertIn('getSubBlock(0,static_cast<size_t>(n))',fn)
        self.assertNotIn('juce::String p(',fn)
        self.assertNotIn('new ',fn)
    def test_true_bypass_with_original_audio(self):
        self.assertIn('rawDelay[0][write]=rawL;',PROCESSOR)
        self.assertIn('rawDelay[c][readIndex]',PROCESSOR)
        self.assertIn('bypassSmoothed.getNextValue()',PROCESSOR)
        self.assertIn('rawDelay',HEADER)
    def test_no_double_multiband(self):
        self.assertIn('extra.multibandOn=false;',PROCESSOR)
        self.assertIn('multiband.process(a,b)',PROCESSOR)
        self.assertIn('multiband.prepare(sr)',PROCESSOR)
        self.assertIn('ThreeBandDynamics multiband;',HEADER)
    def test_27_new_band_parameters_and_legacy_ids(self):
        self.assertIn('layout.add(f("mbLow",',PROCESSOR)
        self.assertIn('layout.add(f("mbMid",',PROCESSOR)
        self.assertIn('layout.add(f("mbHigh",',PROCESSOR)
        for token in ('Threshold','Ratio','Attack','Release','Knee','Makeup','Mode','Enabled','Mute'):
            self.assertIn('p+"'+token+'"',PROCESSOR)
            self.assertIn('pfx+"'+token+'"',EDITOR) if token in ('Mode','Enabled','Mute') else self.assertIn('"'+token+'"',EDITOR)
        self.assertIn('"mbXoverLow"',PROCESSOR)
        self.assertIn('"mbXoverHigh"',PROCESSOR)
    def test_gui_editor_is_real_component(self):
        self.assertIn('class MultibandOverlay final : public juce::Component',EDITOR)
        self.assertIn('APVTS::SliderAttachment',EDITOR)
        self.assertIn('APVTS::ComboBoxAttachment',EDITOR)
        self.assertIn('APVTS::ButtonAttachment',EDITOR)
        self.assertIn('addButton("MB EDIT"',EDITOR)
        self.assertIn('menu.addItem(8,"Open multiband dynamics editor...")',EDITOR)
    def test_stereo_linked_gr_and_bypass(self):
        self.assertIn('std::max(std::abs(bands[j][0]),std::abs(bands[j][1]))',ENGINE)
        self.assertIn('activeMix+=bypassSmooth',ENGINE)
        self.assertIn('gainReductionDb()',ENGINE)
    def test_native_build_target_metadata(self):
        self.assertIn("VERSION = '0.17.7'",(ROOT/'gui_builder.py').read_text())
        self.assertIn("VERSION = '0.17.7'",(ROOT/'mac_cloud_builder.py').read_text())
        self.assertIn('LANGUAGES C CXX',(ROOT/'CMakeLists.txt').read_text())
if __name__=='__main__':unittest.main()
