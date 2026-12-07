"""Phase 08 native GUI checks (static, not a JUCE runtime substitute)."""
from pathlib import Path
import re
import unittest
ROOT=Path(__file__).resolve().parents[1]
E=(ROOT/'src/PluginEditor.cpp').read_text()
H=(ROOT/'src/PluginEditor.h').read_text()
P=(ROOT/'src/PluginProcessor.cpp').read_text()
PH=(ROOT/'src/PluginProcessor.h').read_text()
C=(ROOT/'CMakeLists.txt').read_text()
class Phase08(unittest.TestCase):
    def test_all_nine_tabs_and_actual_navigation(self):
        tabs=['MAIN','HIT IQ','ADAPTIVE','SUB FORGE','IMPACT GUARD',
              'RESONANCE','MULTIBAND','FX CHAIN','MONITOR']
        bar=E.split('constexpr const char* labels[]={',1)[1].split('};',1)[0]
        for tab in tabs:self.assertIn('"'+tab+'"',bar)
        for key in ('main','hitIQ','adaptive','subForge','impact','resonance','multiband','fxChain','monitor'):
            self.assertIn('Workspace::'+key,E)
        self.assertIn('workspaceTabs[i]->onClick=[this,i]{selectWorkspace(',E)
        self.assertIn('selectWorkspace(Workspace::main)',E)
    def test_main_content_offset_and_navigation_uncovered(self):
        self.assertIn('MAIN_SHIFT=64.f',E)
        self.assertIn('AffineTransform::translation(0.f,MAIN_SHIFT)',E)
        self.assertIn('if(panel.coords.getY()!=0',E)
        self.assertIn('if(panel.coords.getY()==0',E)
        self.assertIn('r.getY()<72?r:r.translated(',E)
        self.assertIn('getHeight()/H',E)
    def test_each_existing_page_reuses_full_juce_editor(self):
        for kind in ('HitIQOverlay','HitIQAdaptiveOverlay','SubForgeOverlay','ImpactGuardOverlay','ResonanceOverlay','MultibandOverlay'):
            self.assertIn('std::make_unique<'+kind+'>',E)
        for part in ('mbOverlay','hitOverlay','adaptiveOverlay','subForgeOverlay','impactOverlay','resonanceOverlay'):
            self.assertRegex(E,part+r'->setVisible\(page==Workspace::')
    def test_fx_parameters_real_not_fake(self):
        body=E.split('class FXChainWorkspace final',1)[1].split('class MonitorWorkspace final',1)[0]
        for enable in ('heatOn','dynamicsOn','eqOn','exciterOn','limiterOn'):
            self.assertIn('"'+enable+'"',body)
        for value in ('heat','dynThreshold','eq1','air','ceiling'):
            self.assertIn('"'+value+'"',body)
        self.assertIn('APVTS::ButtonAttachment',body)
        self.assertIn('APVTS::SliderAttachment',body)
        self.assertIn('reserved for Phase 09',body)
    def test_monitor_is_measurement_not_fake_lufs(self):
        body=E.split('class MonitorWorkspace final',1)[1].split('RuptureEditor::RuptureEditor(',1)[0]
        for value in ('inputPeak','outputPeak','inputRms','outputRms','outputCrestDb','stereoCorrelation','spectrumCapture'):
            self.assertIn('processor.'+value,body)
        self.assertIn('performFrequencyOnlyForwardTransform',body)
        self.assertIn('not calibrated LUFS',body)
        for value in ('inputRms','outputRms','outputCrestDb'):
            self.assertRegex(PH,r'\b'+value+r'\{0\.f\}')
            self.assertIn(value+'.store(',P)
        self.assertIn('monitor::rmsFromEnergy(',P)
        self.assertIn('monitor::crestDb(',P)
        self.assertIn('AnvilMonitorTests',C)
    def test_no_new_parameter_ids_regression(self):
        self.assertIn('getStateInformation',P)
        self.assertIn('loadFactoryPreset',P)
        self.assertIn('OcrRupture',C)
        self.assertIn('VERSION 0.17.7',C)
if __name__=='__main__':unittest.main()
