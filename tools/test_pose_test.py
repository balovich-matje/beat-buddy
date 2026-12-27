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

class CalibrationTests(unittest.TestCase):
    def test_chains(self):
        from tools.pose_test import guide
        p=person()
        for s,sign in [('l',1),('r',-1)]:
            for i,key in enumerate('sew',1):
                p[s+key]=[.5+sign*i*.09,.25,.95]
        pts,_=inspect([p],.3)
        lengths=dict(neck=.16,nose=.1,s=.06,e=.08,w=.07,h=.04,k=.12,a=.13)
        result=guide(pts,pts['root'],.8,lengths)
        for s in 'lr':
            self.assertAlmostEqual(np.linalg.norm(result[s+'e']-result[s+'w']),.07)
            self.assertAlmostEqual(np.linalg.norm(result[s+'s']-result[s+'e']),.08)
        del pts['le']
        self.assertNotIn('lw',guide(pts,pts['root'],.8,lengths))

    def test_measurements(self):
        from tools.calibrate_pose import fit, measure
        pts={k:[100*x,100*y] for k,(x,y,_) in person().items()}
        pts.update(crown=[50,0],ls=[60,25],le=[70,25],lw=[80,25],
                   rs=[40,25],re=[30,25],rw=[20,25])
        row=measure(pts,100,95)
        self.assertAlmostEqual(row['e'],.1)
        self.assertEqual(fit([row,row])['ankle_y'],.9)
        with self.assertRaises(ValueError):
            fit([row])

    def test_corrections(self):
        from tools.pose_test import corrections
        original=[[person()]]
        revised=corrections(original,{'0':{'lw':[.2,.3],'ra':None}})
        self.assertNotIn('ra',revised[0][0])
        self.assertIn('ra',original[0][0])
        self.assertEqual(revised[0][0]['lw'],[.2,.3,1])
        with self.assertRaises(ValueError):
            corrections(original,{'0':{'ra':[2,.3]}})

    def test_floor_and_jump(self):
        from tools.pose_test import calibrate_floor, continuity
        frames=[dict(guide=dict(la=[x,y]),flags=[],near_floor=['l'])
                for x,y in [(.4,.7),(.6,.72)]]
        lengths=dict(ankle_y=.85,k=.12,a=.12)
        calibrate_floor(frames,lengths)
        self.assertAlmostEqual(frames[0]['guide']['la'][1],.84)
        self.assertAlmostEqual(frames[1]['guide']['la'][1],.86)
        continuity(frames,50,lengths)
        self.assertIn('check jump la',frames[1]['flags'])
