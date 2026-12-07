"""Prevent reintroduction of MSVC C2248/C3861 errors from build-errors(4).log."""
from pathlib import Path
import re, unittest
ROOT=Path(__file__).resolve().parents[1]
class CompileRepair(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.header=(ROOT/'src/PluginProcessor.h').read_text()
        cls.processor=(ROOT/'src/PluginProcessor.cpp').read_text()
        cls.editor=(ROOT/'src/PluginEditor.cpp').read_text()
        cls.editorH=(ROOT/'src/PluginEditor.h').read_text()
    def test_private_meters_encapsulated(self):
        h=self.header
        self.assertIn('[[nodiscard]] SubForgeTelemetry readSubForgeTelemetry() const noexcept;',h)
        private=h.split('// Phase 05: independent lock-free telemetry')[0].rfind('private:')
        self.assertGreaterEqual(private,0)
        self.assertIn('processor.readSubForgeTelemetry()',self.editor)
        self.assertNotRegex(self.editor,r'processor\.subForge(?:ExternalUsed|ReductionDb|KeyDb|BassDb|OverlapMeter|Correlation|HarmonicsMeter)')
    def test_snapshot_is_lock_free_and_no_allocation(self):
        s=self.processor.split('RuptureProcessor::SubForgeTelemetry RuptureProcessor::readSubForgeTelemetry()',1)[1].split('namespace {',1)[0]
        for n in ('subForgeExternalUsed','subForgeReductionDb','subForgeKeyDb','subForgeBassDb',
                  'subForgeOverlapMeter','subForgeCorrelation','subForgeHarmonicsMeter'):
            self.assertIn(n+'.load(std::memory_order_relaxed)',s)
        for forbidden in ('new ', 'juce::String(', 'std::lock_guard', 'malloc('):
            self.assertNotIn(forbidden,s)
    def test_eq_graph_uses_supported_component_api(self):
        s=self.editor.split('InteractiveEqGraph::InteractiveEqGraph(',1)[1].split('juce::RangedAudioParameter* InteractiveEqGraph::parameter',1)[0]
        self.assertNotIn('setTooltip(',s)
        self.assertIn('setMouseCursor(juce::MouseCursor::PointingHandCursor)',s)
        self.assertIn('void mouseDrag(const juce::MouseEvent&) override;',self.editorH)
    def test_version_consistent(self):
        for f in ('CMakeLists.txt','gui_builder.py','mac_cloud_builder.py','scripts/build_mac.sh',
                  'installer/OCR_RUPTURE.iss','.github/workflows/mac-cloud.yml'):
            self.assertIn('0.17.7',(ROOT/f).read_text(),f)
if __name__=='__main__':unittest.main()
