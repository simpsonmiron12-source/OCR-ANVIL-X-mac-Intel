"""Phase 07 native-source audit; not a substitute for a JUCE/DAW run."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
P=(ROOT/'src/PluginProcessor.cpp').read_text()
H=(ROOT/'src/PluginProcessor.h').read_text()
E=(ROOT/'src/PluginEditor.cpp').read_text()
EH=(ROOT/'src/PluginEditor.h').read_text()
C=(ROOT/'CMakeLists.txt').read_text()
class Phase07(unittest.TestCase):
 def test_parameters(self):
  for name in ('resonanceOn','resonanceMode','resonanceAmount','resonanceSensitivity',
    'resonanceFreq1','resonanceFreq2','resonanceQ','resonanceDecay',
    'resonanceProtect','resonanceSubSafe','resonanceMix'):
   self.assertIn('"'+name+'"',P)
   self.assertIn('"'+name+'"',E)
  self.assertIn('boolean("resonanceOn", "RESONANCE SURGERY Enable", false)',P)
  self.assertIn('assign("resonanceOn",0.f)',P)
 def test_signal_path(self):
  path=P.split('void RuptureProcessor::processBlock(',1)[1].split('void RuptureProcessor::publishHit(',1)[0]
  self.assertLess(path.index('subForge.process(processedL,processedR'),path.index('resonance.process(processedL,processedR'))
  self.assertLess(path.index('resonance.process(processedL,processedR'),path.index('multiband.process(a,b)'))
  self.assertIn('hitIQ.onsetTriggered()',path)
  self.assertIn('resonanceSettings.enabled=read("resonanceOn")>.5f && !bypass',path)
  self.assertIn('rawDelay[0][write]=rawL; rawDelay[1][write]=rawR;',path)
  self.assertNotIn('scratch.setSize(',path)
 def test_live_gui(self):
  self.assertIn('class ResonanceOverlay final',E)
  self.assertIn('std::make_unique<ResonanceOverlay>',E)
  self.assertIn('showResonanceEditor()',E)
  self.assertIn('resonanceOverlay->setBounds',E)
  self.assertIn('RESONANCE SURGERY',E)
  self.assertIn('APVTS::ComboBoxAttachment>(processor.state,"resonanceMode"',E)
  self.assertIn('APVTS::ButtonAttachment>(processor.state,"resonanceOn"',E)
  self.assertIn('std::unique_ptr<ResonanceOverlay> resonanceOverlay',EH)
  for name in ('resonanceFreq1','resonanceFreq2','resonanceConfidence1',
   'resonanceConfidence2','resonanceReduction1','resonanceReduction2','resonanceEnergyDb'):
   self.assertIn('processor.'+name,E)
 def test_builds(self):
  self.assertIn('VERSION 0.17.7',C)
  self.assertIn('AnvilResonanceTests',C)
  self.assertIn('AnvilResonanceTests',(ROOT/'scripts/build_mac.sh').read_text())
  self.assertIn('VERSION="0.17.7"',(ROOT/'scripts/build_mac.sh').read_text())
  for file in ('gui_builder.py','mac_cloud_builder.py'):
   self.assertIn("VERSION = '0.17.7'",(ROOT/file).read_text())
  self.assertIn('v0.17.7',(ROOT/'.github/workflows/mac-cloud.yml').read_text())
  self.assertIn('0.17.7',(ROOT/'installer/OCR_RUPTURE.iss').read_text())
 def test_portable_design(self):
  dsp=(ROOT/'src/dsp/ResonanceSurgery.h').read_text()
  self.assertIn('void analyze() noexcept',dsp)
  self.assertIn('bool onset=false',dsp)
  self.assertIn('std::array<float,window> ring{},hann{}',dsp)
  self.assertNotIn('std::vector<',dsp)
if __name__=='__main__':unittest.main()
