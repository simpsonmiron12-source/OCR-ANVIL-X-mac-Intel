"""Phase 06 integration assertions; not a substitute for native JUCE compile."""
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[1]
P=(ROOT/'src/PluginProcessor.cpp').read_text()
H=(ROOT/'src/PluginProcessor.h').read_text()
E=(ROOT/'src/PluginEditor.cpp').read_text()
EH=(ROOT/'src/PluginEditor.h').read_text()
C=(ROOT/'CMakeLists.txt').read_text()
class Phase06Wiring(unittest.TestCase):
    def test_parameter_ids(self):
        for ident in ('impactOn','impactDrive','impactSustain','impactCeiling','impactProtect',
                      'impactAttack','impactRelease','impactShape','impactDetector','impactPeakSafety'):
            self.assertIn('"'+ident+'"',P)
    def test_guard_order_and_legacy_preservation(self):
        self.assertLess(P.index('advanced.post(x,y)'),P.index('impactGuard.process(x,y)'))
        self.assertLess(P.index('impactGuard.process(x,y)'),P.index('oversampler.processSamplesDown'))
        self.assertIn('&& !impactActive',P)
        self.assertIn('assign("impactOn",0.f)',P)
        self.assertIn('getBusBuffer(buffer,true,1)',P)
        self.assertIn('multiband.process(a,b)',P)
    def test_native_oversampling_and_peak_meter(self):
        self.assertIn('impactGuard.prepare(sr*8.0)',P)
        self.assertIn('TruePeakMonitor truePeakMonitor',H)
        self.assertIn('truePeakMonitor.process',P)
        self.assertIn('impactTruePeak.store',P)
        self.assertIn('peakSafety',P)
    def test_gui_wiring(self):
        for ident in ('impactOn','impactDrive','impactSustain','impactCeiling','impactProtect',
                      'impactAttack','impactRelease','impactShape','impactDetector','impactPeakSafety'):
            self.assertIn('"'+ident+'"',E)
        self.assertIn('std::make_unique<ImpactGuardOverlay>',E)
        self.assertIn('showImpactGuardEditor()',E)
        self.assertIn('impactOverlay->setBounds',E)
        self.assertIn('class ImpactGuardOverlay;',EH)
        self.assertIn('4X OUTPUT TP EST.',E)
    def test_builders(self):
        self.assertIn('VERSION 0.17.7',C)
        self.assertIn('AnvilImpactGuardTests',C)
        self.assertIn('AnvilTruePeakTests',C)
        self.assertIn('VERSION="0.17.7"',(ROOT/'scripts/build_mac.sh').read_text())
        for name in ('gui_builder.py','mac_cloud_builder.py'):
            self.assertIn("VERSION = '0.17.7'",(ROOT/name).read_text())
        self.assertIn('v0.17.7',(ROOT/'.github/workflows/mac-cloud.yml').read_text())
if __name__=='__main__':unittest.main()
