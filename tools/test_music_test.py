import unittest

import numpy as np

from tools.music_test import assess, compare, poses, timing, windows


class ReplayTests(unittest.TestCase):
    def test_duplicate_cannot_fill_missing_beat(self):
        result = timing([5, 21, 1000], np.arange(0, 1500, 500), 500)
        self.assertEqual((result["extra"], result["missed"]), (1, 1))

    def test_loop_and_hold(self):
        self.assertEqual(poses(np.tile([1, 2, 3], 4)), [3, 11, 10, 16, 192])
        self.assertEqual(poses(np.ones(10)), [1, 0, 0, 160, 0])

    def test_localized_changes(self):
        a = np.zeros((1000, 20))
        a[:, 0] = np.arange(len(a)) * 16
        old = windows(a)
        a[625:, 13] = np.arange(375) % 5
        self.assertEqual(compare(old, windows(a))[0][:2], ["10", "Dab"])

    def test_missing_phrase_context(self):
        a = np.zeros((625, 20))
        a[:, 0] = np.arange(len(a)) * 16 + 10000
        a[:, 1] = 120
        label = {"kind": "arms", "from": 11, "to": 18, "bpm": 120}
        self.assertEqual(assess(a, label)["status"], "review")
        label["needs_start_s"] = 5
        self.assertEqual(assess(a, label)["status"], "pass")
        a[:, 8] = -1
        self.assertEqual(assess(a, label)["status"], "review")

    def test_alignment(self):
        a = np.zeros((625, 20))
        a[:, 0] = np.arange(len(a)) * 16
        a[:, 5] = 120
        label = {"kind": "head", "from": 0, "to": 10, "bpm": 120, "phase_ms": 250}
        for shift, expected in [(0, "pass"), (120, "review")]:
            a[:, 16] = np.where((a[:, 0]-250-shift) % 500 < 100, 143, 144)
            self.assertEqual(assess(a, label)["status"], expected)
        self.assertEqual(assess(a[100:], label)["status"], "uncovered")
