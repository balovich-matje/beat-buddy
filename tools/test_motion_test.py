import unittest
import numpy as np
from tools.motion_test import analyze, beat_audit


class PaletteTests(unittest.TestCase):
    def test_colour_and_missing_samples(self):
        from tools.palette_test import compare
        rows = [[200, 76, 59, 57, 200, 68, 53, 50],
                [200, 89, 69, 63, 200, 67, 53, 50],
                [0]*8]
        report = compare(rows, reference=0)
        self.assertEqual(report['source']['flagged'], [1, 2])
        self.assertEqual(report['dark-brown']['flagged'], [2])
        with self.assertRaises(ValueError):
            compare(rows, reference=2)


class MotionTests(unittest.TestCase):
    def setUp(self):
        self.trace = np.zeros((101, 9))
        self.trace[:, 0] = np.arange(101)*16
        self.trace[:, 7] = 1
        self.atlas = np.array([[0., 20, 0, 60, 100, 100, 0]])

    def test_direction_holds(self):
        self.trace[50:,2] = 1
        metrics = analyze(self.trace,self.atlas,{'0': -90},60)[0]['coverage']
        self.assertEqual(metrics['dominant_share'], .5)
        self.assertEqual(metrics['longest_ms'],800)
        self.assertEqual(metrics['poses'],1)
        back = analyze(self.trace,self.atlas,{'0':180},60)[0]['coverage']
        self.assertEqual(back['longest_ms'],1600)

    def events(self, angle=90):
        report, _ = analyze(self.trace, self.atlas, {'0': angle}, 60)
        return report['events']

    def test_mirror_and_angle_wrap(self):
        self.trace[50:, 2] = 1
        self.assertEqual(self.events()[0]['value'], 180)
        self.assertEqual(self.events(175), [])

    def test_travel_only_near_ground(self):
        self.trace[:, 3] = np.linspace(0, .05, len(self.trace))
        self.assertGreater(self.events()[0]['value'], 9)
        self.trace[:, 4] = .08
        self.assertEqual(self.events(), [])

    def test_short_key_missed_at_lower_cadence(self):
        self.trace[2, 2] = 1
        self.assertIn('single frame', [e['kind'] for e in self.events()])
        self.trace[1:3, 2] = [1, 0]
        self.assertEqual(analyze(self.trace, self.atlas, {}, 30)[0]['skipped'], 1)

    def test_cross_pose_plant_and_mirror(self):
        self.trace[:, 5] = np.arange(101) / 50
        self.trace[:, 1] = 207 + np.minimum(3, np.arange(101) // 25)
        atlas = np.repeat(self.atlas, 219, axis=0)
        toes = {str(207+i): 30-20*i for i in range(4)}
        for mirror in (0, 1):
            self.trace[:, 2] = mirror
            self.trace[:, 3] = 0
            def slips():
                report, _ = analyze(self.trace, atlas, {}, 60, toes)
                return [e for e in report['events'] if e['kind'] == 'support drift']
            self.assertEqual(len(slips()), 1)
            self.trace[:, 3] = [(2*mirror-1)*toes[str(int(i))]*.9/512 for i in self.trace[:, 1]]
            self.assertEqual(slips(), [])

    def test_six_view_glide_contact(self):
        self.trace[:,5] = np.arange(101) / 50
        order = [207,208,209,218,216,210]
        self.trace[:,1] = np.take(order,np.minimum(5,(self.trace[:,5]*3).astype(int)))
        atlas = np.repeat(self.atlas,219,axis=0)
        toes = {str(i): 45-j*18 for j,i in enumerate(order)}
        self.trace[:,3] = [-toes[str(int(i))]*.9/512 for i in self.trace[:,1]]
        def slips():
            report,_ = analyze(self.trace,atlas,{},60,toes)
            return [e for e in report['events'] if e['kind']=='support drift']
        self.assertFalse(slips())
        self.trace[self.trace[:,1]==218,3] += .025
        self.assertEqual(len(slips()),1)

    def test_idle_boundary_excluded(self):
        self.trace[50:, 7] = 0
        self.trace[50:, 2] = 1
        self.assertEqual(self.events(), [])

    def test_clock_and_missing_swing_are_independent(self):
        self.trace[:, 5:7] = self.trace[:, 0:1] / 500
        self.trace[32:34, 1] = 143
        ref = dict(bpm=120, phase_ms=0, **{'from': .1, 'to': 1.4})
        score = beat_audit(self.trace, 'Headbanging', ref)
        self.assertEqual(score['expected'], 2)
        self.assertEqual(score['input_clock']['missed'], 0)
        self.assertEqual(score['impact']['missed'], 1)
        self.assertEqual(score['impact']['median_ms'], 12)

    def test_dab_release_is_not_another_hit(self):
        self.trace[:, 1] = 95
        self.trace[29:32, 1] = 98
        self.trace[32:60, 1] = 100
        self.trace[60:63, 1] = 102
        ref = dict(bpm=120, phase_ms=0, **{'from': .1, 'to': 1.4})
        score = beat_audit(self.trace, 'Dab', ref)
        self.assertEqual(score['impact']['count'], 2)
        self.assertEqual(score['impact']['missed'], 0)
