"""Asset geometry and JUCE layering checks. Native UI still requires a JUCE build."""
import unittest
from pathlib import Path
from PIL import Image, ImageOps, ImageChops
ROOT=Path(__file__).resolve().parents[1]
E=(ROOT/'src/PluginEditor.cpp').read_text()
A=ROOT/'Assets/Procedural'
class XSpeakerTests(unittest.TestCase):
    def test_symmetric_independent_rgba_layers(self):
        for prefix in ('mesh','speaker_underglow','speaker_brace'):
            with Image.open(A/f'{prefix}_left.png') as l, Image.open(A/f'{prefix}_right.png') as r:
                self.assertEqual(l.mode,'RGBA');self.assertEqual(l.size,(608,1328))
                self.assertEqual(r.mode,'RGBA');self.assertEqual(l.size,r.size)
                self.assertIsNone(ImageChops.difference(ImageOps.mirror(l),r).getbbox())
                self.assertEqual(l.getchannel('A').getextrema()[0],0)
    def test_speaker_has_two_diagonal_arms_and_open_center(self):
        with Image.open(A/'speaker_brace_left.png') as l:
            a=l.getchannel('A')
            self.assertGreater(a.getpixel((85*4,43*4)),190)
            self.assertGreater(a.getpixel((85*4,289*4)),190)
            self.assertEqual(a.getpixel((85*4,166*4)),0)
            self.assertEqual(a.crop((0,100*4,152*4,232*4)).getextrema()[1],0)
    def test_perforation_reveals_red_light(self):
        with Image.open(A/'mesh_left.png') as l, Image.open(A/'speaker_underglow_left.png') as g:
            # Count genuine light apertures in the cavity, not the outer silhouette.
            count=0
            for y in range(30*4,300*4,2):
                for x in range(25*4,48*4,2):
                    r,gg,b,a=g.getpixel((x,y))
                    count+=int(l.getpixel((x,y))[3]==0 and a>45 and r>3*gg)
            self.assertGreater(count,2000)
    def test_runtime_layering_and_audio_response(self):
        body=E.split('void RuptureEditor::paintReactor(',1)[1].split('void RuptureEditor::paintReactorEmission(',1)[0]
        self.assertIn('const float brightness=.42f+.58f*energy;',body)
        self.assertIn('reactorLevel',body)
        self.assertLess(body.index('g.drawImage(illumination'),body.index('g.drawImage(metal'))
        self.assertLess(body.index('grille(grilleR'),body.index('g.drawImage(reactor'))
        top=E.split('void RuptureEditor::paintOverChildren(',1)[1].split('void RuptureEditor::paintDisplays(',1)[0]
        self.assertLess(top.index('paintReactorEmission(g);'),top.index('g.drawImage(braceL'))
        self.assertIn('Workspace::main',top)
        self.assertIn('Assets/Procedural/*.png',(ROOT/'CMakeLists.txt').read_text())
    def test_regeneration(self):
        self.assertIn('build_x_speakers.py',(ROOT/'tools/render_hardware_materials.py').read_text())
if __name__=='__main__':unittest.main()
