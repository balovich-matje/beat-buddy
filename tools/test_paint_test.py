import unittest

import numpy as np

from tools.paint_test import compare


class PaintTests(unittest.TestCase):
    def setUp(self):
        self.paint = np.zeros((6, 11))
        for i in range(6):
            self.paint[i, :3] = (i+1)*16000000 + np.arange(3)*100000
            self.paint[i, 3:6] = [i+1, i+1, 36]
        self.paint[:, 7] = 1
        self.expected = np.zeros((6, 9))
        self.expected[:, 0] = np.arange(1, 7)*16
        self.expected[:, 1] = 36
        self.expected[:, 7] = 1
        self.centers = np.zeros((6, 2))

    def score(self):
        return compare(self.paint, self.expected, self.centers)

    def test_repeated_drawings_are_not_stalls(self):
        self.paint[:, 9] = np.arange(6)*.02
        self.centers[:, 0] = np.arange(6)*2
        self.assertFalse(self.score()['events'])
        self.centers[3, 0] += 5
        self.assertEqual(self.score()['events'][0]['kind'], 'translation error')

    def test_activation_is_separate_from_stutter(self):
        self.paint[0, 7] = 0
        self.paint[1:, :3] += 80000000
        self.paint[4:, :3] += 32000000
        self.paint[4:, 3] += 2
        r = self.score()
        self.assertEqual((r['active_gaps'], r['coalesced']), (1, 2))
        self.assertEqual(r['active_interval_ms']['max'], 48)
        self.assertIn('audio activation gap', [x['kind'] for x in r['events']])

    def test_transition_delay_and_missing_run(self):
        self.expected[2:4, 1] = 37
        self.assertEqual(self.score()['unmatched_runs'], 1)
        self.paint[3, 5] = 37
        self.assertEqual(self.score()['unmatched_runs'], 0)
        self.assertEqual(self.score()['pose_disagreements'], 1)

    def test_invalid_time(self):
        self.paint[2, :3] = 0
        with self.assertRaises(ValueError):
            self.score()
