import unittest
from pathlib import Path
R=Path(__file__).resolve().parents[1]
P=(R/'src/PluginProcessor.cpp').read_text(); E=(R/'src/PluginEditor.cpp').read_text(); A=(R/'src/dsp/AnvilModules.h').read_text(); D=(R/'src/dsp/ParallelSizzle.h').read_text(); C=(R/'src/dsp/RuptureEngine.h').read_text()
class ParallelWiring(unittest.TestCase):
 def test_shared_controls(self):
  for x in ('sizzle','sizzleMode','sizzleOn','air','grit'):
   self.assertIn('read("'+x+'")',P)
  self.assertIn('addKnob("sizzle"',E);self.assertIn('{"sizzle","AMOUNT"}',E)
  self.assertIn('makeCombo(mode,{"GRIT","CRUSH","EXCITER"},"sizzleMode")',E)
  self.assertIn('addCombo("sizzleMode",{"GRIT","CRUSH","EXCITER"}',E)
  self.assertIn('makeSwitch(enable,"sizzleOn","ENABLE")',E)
 def test_authoritative_parallel_path(self):
  self.assertIn('extra.parallelSizzle=read("sizzleParallel")',P)
  self.assertIn('advanced.textureDelta(a,b,dl,dr)',P)
  self.assertLess(C.index('branch(x[0],x[1],deltaL,deltaR)'),C.index('v = shape(v, drive, driveNorm'))
  self.assertLess(C.index('v = shape(v, drive, driveNorm'),C.index('v += c==0?deltaL:deltaR'))
  self.assertLess(C.index('v += c==0?deltaL:deltaR'),C.index('const float clipInput'))
  self.assertIn('parallel.process(left,right,dl,dr)',A)
 def test_real_meter_and_status(self):
  self.assertIn('sizzleWetPeak.store(bypass?0.f:wetSizzlePeak',P)
  self.assertGreaterEqual(E.count('processor.sizzleWetPeak.load('),2)
  self.assertIn('MASTER BYPASS IS ON',E);self.assertIn('NO WET SIGNAL',E)
 def test_isolated_presets(self):
  for name in ('16 / Sizzle GRIT Isolated','17 / Sizzle CRUSH Isolated','18 / Sizzle EXCITER Isolated'):
   self.assertIn(name,(R/'src/FactoryPresets.h').read_text())
  self.assertIn('assign("sizzleMode",float(index-15))',P)
 def test_build_targets(self):
  self.assertEqual((R/'CMakeLists.txt').read_text().count('add_executable(AnvilParallelSizzleTests'),2)
  self.assertIn('AnvilParallelSizzleTests',(R/'scripts/build_mac.sh').read_text())
if __name__=='__main__':unittest.main()
