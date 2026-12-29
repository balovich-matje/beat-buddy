import unittest
import numpy as np
from tools.art_audit import inspect


class ArtworkTest(unittest.TestCase):
    def test_edge_and_components(self):
        im = np.zeros((512,512,4), dtype=np.uint8)
        self.assertEqual(inspect(im)['review'], ['empty'])
        im[60:470,190:300,3] = 255
        self.assertFalse(inspect(im)['review'])
        im[:10,:10,3] = 255
        self.assertIn('clipped', inspect(im)['review'])
        self.assertIn('detached pixels', inspect(im)['review'])

    def test_halo(self):
        im = np.zeros((512,512,4), dtype=np.uint8)
        im[60:470,190:300,3] = 255
        im[70:190,189] = (255,255,255,110)
        self.assertIn('light fringe', inspect(im)['review'])
        im[70:190,189,3] = 255
        self.assertNotIn('light fringe', inspect(im)['review'])
