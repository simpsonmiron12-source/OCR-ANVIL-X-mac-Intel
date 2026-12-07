#!/usr/bin/env python3
"""Static, offline build preflight (not a substitute for compiling JUCE)."""
from pathlib import Path
import re
import unittest
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
EDITOR=(ROOT/'src/PluginEditor.cpp').read_text(encoding='utf8')
PROCESSOR=(ROOT/'src/PluginProcessor.cpp').read_text(encoding='utf8')
CMAKE=(ROOT/'CMakeLists.txt').read_text(encoding='utf8')
class GuiWiringTest(unittest.TestCase):
 def test_all_visible_attachments_have_parameters(self):
  declared=set(re.findall(r'\b(?:f|choice|boolean)\("(\w+)"\s*,',PROCESSOR))
  for func in ('addKnob','addToggle','addCombo'):
   ids=re.findall(r'\b'+func+r'\("(\w+)"\s*,',EDITOR)
   self.assertGreaterEqual(len(ids),2,func)
   self.assertEqual([x for x in ids if x not in declared],[],func)
 def test_no_composite_gui_screenshot_or_crop_resources(self):
  self.assertNotIn('anvil_x_reference',EDITOR)
  self.assertNotIn('tile_upper_left',EDITOR)
  self.assertNotIn('Assets/UI/*.png',CMAKE)
  self.assertNotIn('Assets/UI_assembled_preview',CMAKE)
  self.assertTrue('Assets/Procedural/*.png' in CMAKE)
  self.assertFalse((ROOT/'Assets/anvil_x_reference.png').exists())
 def test_procedural_assets_exist(self):
  folder=ROOT/'Assets'/'Procedural'
  for name in ['panel_header.png','panel_punch.png','panel_reactorbay.png','panel_footer.png',
               'knob_large.png','knob_medium.png','knob_small.png',
               'button_idle.png','button_pressed.png','led_on.png','led_off.png','reactor_hero.png']:
   with self.subTest(name=name):
    with Image.open(folder/name) as image:
     self.assertGreaterEqual(image.width,90)
     self.assertGreaterEqual(image.height,40)
  self.assertGreaterEqual(len(list(folder.glob('*.png'))),20)
 def test_actual_audio_and_controls(self):
  self.assertIn('renderAudition(buffer);',PROCESSOR)
  self.assertIn('advanced.preTone(x,y);',PROCESSOR)
  self.assertIn('engine.processWithParallel(x,y,',PROCESSOR)
  self.assertIn('advanced.textureDelta(a,b,dl,dr);',PROCESSOR)
  self.assertIn('advanced.post(x,y);',PROCESSOR)
  self.assertIn('loadAuditionAudio(f)',EDITOR)
  self.assertIn('setValueNotifyingHost',EDITOR)
  self.assertIn('SliderAttachment',EDITOR)
  self.assertIn('ButtonAttachment',EDITOR)
  self.assertIn('ComboBoxAttachment',EDITOR)
  self.assertIn('performFrequencyOnlyForwardTransform',EDITOR)
  # Calling setSize before creating children must be followed by a final resized().
  self.assertRegex(EDITOR,r'addButton\("EXTRA"[\s\S]*?resized\(\);\s*selectWorkspace\(Workspace::main\);\s*startTimerHz')
  self.assertIn('FORMATS ${RUPTURE_FORMATS}',CMAKE)
  self.assertIn('IS_SYNTH FALSE',CMAKE)
if __name__=='__main__':unittest.main()
