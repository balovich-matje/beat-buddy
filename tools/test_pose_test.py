import unittest
import numpy as np
from PIL import Image
from tools.pose_test import angle, analyze, inspect, transitions, KEYS
from tools.pose_art import analyze_sprite, limits


def person():
    p = {k:[.5,.5,.8] for k in KEYS}
    p.update(nose=[.5,.1,.9],neck=[.5,.25,.9])
    for s,x in [('l',.4),('r',.6)]:
        for k,y in zip('hka',[.5,.7,.9]):
            p[s+k]=[x,y,.9]
    return p


class PoseTests(unittest.TestCase):
    def test_cycles(self):
        r = analyze([[person()]]*240,50,150,4,8,.3,dict(neck=.2,nose=.1,s=.1,h=.1,k=.2,a=.2))
        self.assertEqual([len(s) for s in r['cycles']], [32]*3)
        self.assertEqual(r['cycles'][1][0],80)
        self.assertEqual(r['stats']['planted_knee'],[180]*3)
        self.assertAlmostEqual(limits(r)['max_span'],.37)
        self.assertNotIn('lw',r['frames'][0]['guide'])

    def test_ambiguity(self):
        self.assertFalse(inspect([person(),person()],.3)[0])
        p=person()
        p['le'][2]=.1
        self.assertNotIn('le',inspect([p],.3)[0])
        with self.assertRaises(ValueError):
            analyze([[]],50,150,4,8,.3,{})

    def test_knee(self):
        zero=np.zeros(2)
        self.assertEqual(angle(np.array([1,0]),zero,np.array([0,1])),90)
        self.assertIsNone(angle(zero,zero,zero))

    def test_swap(self):
        p=inspect([person()],.3)[0]
        q=dict(p)
        for k in 'ka':
            q['l'+k],q['r'+k]=p['r'+k],p['l'+k]
        self.assertIn('possible side swap ka', transitions(p,q,.8))

    def test_silhouette_without_pose(self):
        im=Image.new('RGBA',(100,100))
        for x in (10,90):
            im.putpixel((x,95),(0,0,0,255))
        im.putpixel((50,5),(0,0,0,255))
        result=analyze_sprite(im,[],.3,dict(max_span=.63,min_knee=122))
        self.assertTrue(result['incomplete_knees'])
        self.assertIn('wide boot span',result['evidence'])
