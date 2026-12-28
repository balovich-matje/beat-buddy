"""Track two manually marked shoe points during a short proposed contact."""
import argparse
import json
from pathlib import Path

import numpy as np


def track(images, points, tolerance=1.5):
    import cv2

    images = iter(images)
    last = next(images)
    start = np.asarray(points, np.float32).reshape(2, 2)
    prev = start
    trace = [start.tolist()]
    for image in images:
        now, valid, _ = cv2.calcOpticalFlowPyrLK(last, image, prev, None)
        if not valid.all():
            break
        back, valid, _ = cv2.calcOpticalFlowPyrLK(image, last, now, None)
        if not valid.all() or np.max(np.linalg.norm(back-prev, axis=1)) > tolerance:
            break
        trace.append(now.tolist())
        prev, last = now, image
    peak = np.linalg.norm(np.asarray(trace)-start, axis=2).max(axis=0)
    return dict(toe_heel=trace, peak_px=peak.round(2).tolist())


def main():
    import cv2

    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('folder', type=Path)
    cli.add_argument('start', type=int, help='zero-based source index')
    cli.add_argument('count', type=int)
    cli.add_argument('--points', nargs=4, type=float, required=True,
                     metavar=('TOE_X','TOE_Y','HEEL_X','HEEL_Y'))
    args = cli.parse_args()
    files = sorted(args.folder.glob('*.png'))
    if args.start < 0 or args.count < 2 or args.start+args.count > len(files):
        cli.error('Select a valid contact window of at least two frames')
    images = (cv2.imread(str(f), cv2.IMREAD_GRAYSCALE)
              for f in files[args.start:args.start+args.count])
    result = track(images, args.points)
    print(json.dumps(dict(result, start=args.start, lost=len(result['toe_heel']) < args.count)))


if __name__ == '__main__':
    main()
