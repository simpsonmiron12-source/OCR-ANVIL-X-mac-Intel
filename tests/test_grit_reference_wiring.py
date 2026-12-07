import pathlib,unittest
R=pathlib.Path(__file__).resolve().parents[1]
P=(R/'src/PluginProcessor.cpp').read_text(); E=(R/'src/PluginEditor.cpp').read_text(); D=(R/'src/dsp/GritTexture.h').read_text(); A=(R/'src/dsp/AnvilModules.h').read_text()
class ReferenceGrit(unittest.TestCase):
 def test_independent_parameter_preserves_two_choice_automation(self):
  self.assertIn('choice("gritStyle", "Grit Style", {"CLEAN GRIT", "TRUNK GRIT"}, 0)',P)
  self.assertIn('boolean("gritReference", "808 Harmonic GRIT", false)',P)
  self.assertIn('extra.gritStyle=read("gritReference")>.5f?2:',P)
  self.assertIn('std::clamp(next.gritStyle,0,2)',A)
  self.assertIn('if(settings.style==2) return referenceWet(channel,input)',D)
 def test_visible_switch_and_preset(self):
  self.assertIn('makeSwitch(referenceMode,"gritReference","808 GRIT")',E)
  self.assertIn('referenceMode.view->setBounds(',E)
  self.assertIn('assign("gritReference",1.f)',P)
  self.assertIn('15 / 808 Harmonic GRIT',(R/'src/FactoryPresets.h').read_text())
 def test_both_build_paths(self):
  self.assertEqual((R/'CMakeLists.txt').read_text().count('add_executable(AnvilGritReferenceTests'),2)
  self.assertIn('AnvilGritReferenceTests',(R/'scripts/build_mac.sh').read_text())
if __name__=='__main__':unittest.main()
