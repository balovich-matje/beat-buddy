import importlib.util
from pathlib import Path
import tempfile
import unittest

import numpy as np

if __package__:
    from .pose_widths import measure, played, summarize
else:
    from pose_widths import measure, played, summarize


class WidthTests(unittest.TestCase):
    @unittest.skipUnless(importlib.util.find_spec("cv2"), "OpenCV required for widths")
    def test_foot_separation_does_not_inflate_calf_width(self):
        mask = np.zeros((512, 512), np.uint8)
        mask[50:200, 150:300] = 255
        mask[200:300, 200:250] = 255
        mask[300:460, 200:230] = 255
        mask[300:460, 320:350] = 255
        row = measure(mask)
        self.assertEqual(row, dict(height=410, head=150, torso=50, calf=30))
        mask[380:] = 0
        tuck = measure(mask)
        self.assertIsNone(tuck['calf'])
        self.assertEqual(summarize([row, tuck])['calf'], 30)

    def test_unique_active_frames_across_input_files(self):
        with tempfile.TemporaryDirectory() as folder:
            files = [Path(folder)/str(i) for i in range(2)]
            files[0].write_text('0 6 0 0 0 0 0 0 0\n16 33 0 0 0 0 0 1 0\n')
            files[1].write_text('0 33 1 0 0 0 0 1 0\n16 34 0 0 0 0 0 1 0\n')
            self.assertEqual(played(files), {33, 34})
