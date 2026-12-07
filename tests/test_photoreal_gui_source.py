"""Static JUCE editor/asset preflight; supplement, not a Windows compiler."""
from pathlib import Path
import re
import unittest
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
CPP=(ROOT/'src'/'PluginEditor.cpp').read_text(encoding='utf-8')
GEN=(ROOT/'tools'/'generate_procedural_assets.py').read_text(encoding='utf-8')
UPGRADE=(ROOT/'tools'/'upgrade_materials.py').read_text(encoding='utf-8')
ASSETS=ROOT/'Assets'/'Procedural'
class PhotorealGui(unittest.TestCase):
    def test_juce9_combobox_private_label_collision_is_fixed(self):
        self.assertNotRegex(CPP,r'(?<!\w)label\(')
        self.assertRegex(CPP,r'void drawNativeText\(')
        self.assertRegex(CPP,r'void MetalCombo::paint\(')
        self.assertNotRegex(CPP,r'drawNativeText\(g,getText\(\)')
    def test_new_assets_are_independently_packaged(self):
        for path in ['mesh_left.png','mesh_right.png','knob_socket.png','glass_highlight.png',
                     'knob_large.png','knob_medium.png','knob_small.png','reactor_hero.png','tube_lamp.png']:
            with self.subTest(path=path):
                with Image.open(ASSETS/path) as im:
                    self.assertEqual(im.mode,'RGBA')
                    self.assertGreater(im.width,80)
        self.assertIn('render_hardware_materials.py',GEN)
        self.assertIn('render_hardware_materials.py',UPGRADE)
        self.assertGreaterEqual(len(list(ASSETS.glob('*.png'))),28)
    def test_dynamic_elements_not_a_flattened_reference(self):
        self.assertIn('g.addTransform(juce::AffineTransform::rotation',CPP)
        self.assertIn('paintDisplays(g)',CPP)
        self.assertIn('paintMeters(g)',CPP)
        self.assertIn('mesh_left_png',CPP)
        self.assertIn('glass_highlight_png',CPP)
        self.assertIn('SliderAttachment',CPP)
        self.assertIn('ButtonAttachment',CPP)
        self.assertIn('ComboBoxAttachment',CPP)
        self.assertNotIn('anvil_x_reference.png',CPP)
    def test_assets_used_by_named_resource_exist(self):
        for name in re.findall(r'art\("([a-z0-9_]+_png)"\)',CPP):
            with self.subTest(name=name):
                file=ASSETS/(name[:-4]+'.png')
                self.assertTrue(file.is_file(),file)
if __name__=='__main__':unittest.main()
