import unittest
import numpy as np
from tools.motion_test import analyze


class MotionTests(unittest.TestCase):
    def setUp(self):
        self.trace = np.zeros((101, 9))
        self.trace[:, 0] = np.arange(101)*16
        self.trace[:, 7] = 1
        self.atlas = np.array([[0., 20, 0, 60, 100, 100, 0]])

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

    def test_idle_boundary_excluded(self):
        self.trace[50:, 7] = 0
        self.trace[50:, 2] = 1
        self.assertEqual(self.events(), [])
