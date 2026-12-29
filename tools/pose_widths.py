"""Compare chibi silhouette thickness in native 512px sprites used by a replay.

Use upright same-facing poses as reference. Measurements are silhouette proxies.
Overlapping limbs, flying hair and foreshortening need visual review.
Requires OpenCV. Use motion_test.py nine-column traces and native pose IDs.
Example for a side-view sequence:
    python3 tools/pose_widths.py "$PACK" .build/lab/live-Jumpstyle2.txt \
        --reference 39 40 59 60 61 --group 243 250 --group 251 258 --group 259 266
The output includes every active footwork sprite and all nominated groups.
Select a different set of anchors for other camera angles.
"""
import argparse
import json
from pathlib import Path
from statistics import median

import numpy as np
from PIL import Image


def measure(alpha, standing=410):
    """Use local inscribed diameters to avoid counting the air between legs."""
    import cv2

    mask = np.uint8(alpha >= 128)
    if not mask.any():
        raise ValueError('No opaque silhouette')
    ys = np.where(mask)[0]
    height = int(ys.max() - ys.min() + 1)
    widths = cv2.distanceTransform(mask, cv2.DIST_L2, 5).max(axis=1) * 2
    widths = widths[ys.min():ys.max()+1]

    def band(start, stop):
        sample = widths[round(standing*start):round(standing*stop)]
        return round(float(np.median(sample)), 2) if len(sample) else None

    # A tucked pose may have boots where a calf usually sits. Do not scale
    # its anatomy to standing height or report a spurious thin calf.
    upright = height >= standing*.93
    return dict(height=height, head=round(float(max(widths[:round(standing*.36)])), 2),
                torso=band(.417, .478) if upright else None,
                calf=band(.78, .842) if upright else None)


def summarize(rows):
    stats = {}
    for metric in ('height', 'head', 'torso', 'calf'):
        values = [r[metric] for r in rows if r[metric] is not None]
        stats[metric] = round(median(values), 2) if values else None
    return stats


def played(traces):
    poses = set()
    for trace in traces:
        data = np.loadtxt(trace, ndmin=2)
        if data.shape[1] != 9 or not np.isfinite(data).all():
            raise ValueError(f'Invalid motion trace {trace}')
        poses.update(int(n) for n in data[data[:, 7] > 0, 1])
    return poses


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('pack', type=Path)
    cli.add_argument('traces', type=Path, nargs='+')
    cli.add_argument('--reference', type=int, nargs='+', required=True, help='native pose IDs')
    cli.add_argument('--group', type=int, nargs=2, metavar=('FIRST','LAST'),
                     action='append', default=[], help='inclusive range, includes unplayed poses')
    cli.add_argument('--standing', type=int, default=410)
    cli.add_argument('--out', type=Path, default=Path('.build/widths.json'))
    args = cli.parse_args()
    if not 100 <= args.standing <= 512:
        cli.error('Expected standing height between 100 and 512 px')
    skin = json.loads((args.pack/'pack.json').read_text())['skins'][0]
    names = skin['footwork']
    active = played(args.traces)
    ids = active.union(args.reference)
    for first, last in args.group:
        if first < 31 or first > last or last >= 31+len(names):
            cli.error('Expected inclusive footwork pose range from this pack')
        ids.update(range(first, last+1))
    frames = {}
    for i in sorted(ids):
        if not 31 <= i < 31+len(names):
            cli.error(f'Pose {i} outside first skin footwork')
        name = names[i-31]
        path = (args.pack/name).resolve()
        if path.parent != args.pack.resolve():
            cli.error(f'Unexpected sprite path {name}')
        with Image.open(path, formats=['PNG']) as image:
            if image.mode != 'RGBA' or image.size != (512,512):
                cli.error(f'{name} must be 512x512 RGBA')
            metrics = measure(np.asarray(image.getchannel('A')), args.standing)
        frames[i] = dict(file=name, played=i in active, **metrics)
    baseline = summarize([frames[i] for i in args.reference])
    print(len(active), 'active poses. Median reference widths', baseline)
    groups = []
    for first, last in args.group:
        values = summarize([frames[i] for i in range(first, last+1)])
        groups.append(dict(first=first, last=last, medians=values))
        print(first, last, values)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(dict(reference=args.reference, medians=baseline,
                                        groups=groups, frames=frames), indent=2))


if __name__ == '__main__':
    main()
