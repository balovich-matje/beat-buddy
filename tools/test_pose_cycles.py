import unittest
import numpy as np
from pose_cycles import aligned, smooth_arms
from material_test import compare, measure


class CycleTests(unittest.TestCase):
    def test_borrow(self):
        g = {k:[.4,.5] for k in ('root','la','ra','lw','rs')}
        donor = dict(g, re=[.45,.5], rw=[.48,.5])
        report = dict(cycles=[[0],[4]], fps=4, bpm=60,
                      frames=[dict(guide=g,flags=[]) for _ in range(5)])
        report['frames'][4]['guide'] = donor
        self.assertEqual(aligned(report)[0]['inferred'],dict(re=4,rw=4))
        self.assertNotIn('rw',g)
        report['frames'][4]['flags'] = ['check jump rw']
        self.assertIn('rw',aligned(report)[0]['missing'])

    def test_seam(self):
        rows = [dict(guide=dict(ls=[0,0],lw=[i==0,0],la=[i,1]),inferred={})
                for i in range(6)]
        filtered = smooth_arms(rows)
        self.assertEqual(filtered[-1]['guide']['lw'],filtered[1]['guide']['lw'])
        self.assertEqual(filtered[-1]['guide']['la'],[5,1])
        self.assertEqual(rows[0]['guide']['lw'][0],1)

    def test_materials(self):
        tile = np.full((100,100,4),255,np.uint8)
        tile[:30,:,:3] = [70,55,47]
        tile[30:50,:,:3] = [240,190,150]
        base = measure(tile)
        tile[:30,:,:3] = [120,100,90]
        self.assertEqual(compare([base]*3+[measure(tile)],3)[3]['review'],['highlight'])
