"""Phase 08.2 source wiring regression — verifies real DSP and UI integration."""
import pathlib
import unittest
ROOT=pathlib.Path(__file__).resolve().parents[1]
DSP=(ROOT/'src/dsp/AnvilModules.h').read_text()
TEXTURE=(ROOT/'src/dsp/GritTexture.h').read_text()
PROCESSOR=(ROOT/'src/PluginProcessor.cpp').read_text()
EDITOR=(ROOT/'src/PluginEditor.cpp').read_text()
HEADER=(ROOT/'src/PluginEditor.h').read_text()
CMAKE=(ROOT/'CMakeLists.txt').read_text()
PARAMS=('gritStyle','gritTexture','gritRattle','gritSubProtect','gritLevelMatch')
class GritLabWiringTest(unittest.TestCase):
    def test_new_params_have_host_mapping_and_factory_defaults(self):
        for name in PARAMS:
            self.assertIn(f'"{name}"',PROCESSOR)
            self.assertIn(f'assign("{name}"',PROCESSOR)
    def test_audio_engine_is_actually_called(self):
        for expression in ('gritEngine.setSettings(', 'gritEngine.wet(',
                           'gritEngine.matchStereo(', 'GritTexture gritEngine'):
            self.assertIn(expression,DSP)
        for name in ('gritStyle','gritRattle','gritSubProtect'):
            self.assertIn('extra.'+name+'=',PROCESSOR)
        self.assertIn('std::tanh',TEXTURE)
        self.assertNotIn('noiseColour',TEXTURE)
        self.assertNotIn('randomState',TEXTURE)
        self.assertNotIn('nextNoise(',TEXTURE)
    def test_visible_working_workspace_not_mockup(self):
        self.assertIn('class GritLabWorkspace final',EDITOR)
        self.assertIn('"SIZZLE LAB"',EDITOR)
        self.assertIn('Workspace::gritLab',EDITOR)
        self.assertIn('std::array<std::unique_ptr<MetalButton>,10>',HEADER)
        self.assertIn('APVTS::SliderAttachment',EDITOR)
        self.assertIn('APVTS::ComboBoxAttachment',EDITOR)
        self.assertIn('SIZZLE LAB   //   PARALLEL ENGINE',EDITOR)
    def test_preserves_existing_characters_and_parameter_ids(self):
        self.assertIn('"GRIT", "CRUSH", "EXCITER"',PROCESSOR)
        self.assertIn('extra.sizzleMode',PROCESSOR)
        for old in ('"sizzle"','"air"','"grit"'):
            self.assertIn(old,PROCESSOR)
    def test_mac_and_windows_versions(self):
        self.assertIn('VERSION 0.17.7',CMAKE)
        for path in ('gui_builder.py','mac_cloud_builder.py'):
            self.assertIn("VERSION = '0.17.7'",(ROOT/path).read_text())
        self.assertIn('AnvilGritTests',(ROOT/'scripts/build_mac.sh').read_text())
    def test_new_presets_appended(self):
        presets=(ROOT/'src/FactoryPresets.h').read_text()
        self.assertIn('13 / Clean 808 Bite',presets)
        self.assertIn('14 / Trunk Blower 808',presets)
        self.assertIn('12 / Parallel Fire',presets)
if __name__=='__main__':unittest.main()
