import unittest

import numpy as np

from tools.pose_audit import flags, predict


class AuditTest(unittest.TestCase):
    def test_mirror_and_holdout(self):
        head = np.zeros((12, 12, 4))
        head[:, :3] = 1
        refs = {31: head, 32: head[:, ::-1], 33: np.zeros_like(head)}
        self.assertEqual(predict(head, refs, {31:0, 32:90, 33:0}, omit=31), (-90, 1.))

    def test_conflicting_labels_are_uncertain(self):
        head = np.zeros((12, 12, 4))
        self.assertEqual(predict(head, {31:head,32:head}, {31:0,32:-90}), (None,0.))

    def test_tuck_is_not_a_thin_calf(self):
        ref = dict(head=150, torso=50, calf=34)
        self.assertEqual(flags(dict(head=149, torso=None, calf=None), ref), [])
        self.assertEqual(flags(dict(head=149, torso=48, calf=27), ref), ['calf'])
