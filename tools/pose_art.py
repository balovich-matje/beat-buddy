"""Review a sequence of transparent pose PNGs against a local pose_test report."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

import numpy as np
from PIL import Image

if __package__:
    from .pose_test import ROOT, inspect, bends, scan, band
else:
    from pose_test import ROOT, inspect, bends, scan, band


def limits(report):
    scale = report['stats']['scale']
    spans = [abs(f['points']['la'][0]-f['points']['ra'][0])/scale
             for f in report['frames'] if len(f['near_floor']) == 2]
    knees = report['stats']['planted_knee']
    if len(spans) < 5 or knees is None:
        raise ValueError('Insufficient two-foot samples or knee observations')
    # Sprite silhouettes include boots. Allow padding beyond ankle centres.
    return dict(max_span=round(band(spans)[2]+.12, 3), min_knee=knees[0]-10)


def analyze_sprite(image, people, threshold, bounds):
    alpha = np.asarray(image.getchannel('A'))
    y, x = np.where(alpha > 150)
    if not len(y):
        raise ValueError('Empty sprite')
    height = int(np.ptp(y))+1
    bottom = y.max()
    width = float(np.ptp(x[y >= bottom-.10*height]))/height
    p, warnings = inspect(people, threshold)
    angles = bends(p)
    evidence = []
    if width > bounds['max_span']:
        evidence.append('wide boot span')
    incomplete = len(angles) < 2 or None in angles.values()
    for side, angle in angles.items():
        ankle = p[side+'a'][1] * image.height
        if angle is not None and abs(bottom-ankle) < .12*height and angle < bounds['min_knee']:
            evidence.append('low knee angle ' + side)
    return dict(span=round(width,3), height=height, angles=angles, evidence=evidence,
                joint_warnings=warnings, incomplete_knees=incomplete, review=bool(incomplete or evidence))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference', type=Path)
    parser.add_argument('sprites', nargs='+', type=Path)
    parser.add_argument('--out', type=Path, default=ROOT/'.build/poses/art.json')
    args = parser.parse_args()
    report = json.loads(args.reference.read_text())
    bounds = limits(report)
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        for i, path in enumerate(args.sprites):
            with Image.open(path, formats=['PNG']) as im:
                if im.width != im.height or im.mode != 'RGBA':
                    parser.error(f'{path}: expected square RGBA PNG')
            shutil.copyfile(path, folder/f'{i:06}.png')
        exe = folder/'scan'
        subprocess.run(['swiftc', ROOT/'tools/pose_scan.swift','-o',exe], check=True)
        detections = scan(exe,folder)
        if len(detections) != len(args.sprites):
            raise ValueError('Incomplete sprite scan')
        for path, people in zip(args.sprites,detections):
            with Image.open(path) as im:
                row = analyze_sprite(im,people,report['threshold'],bounds)
            rows.append(dict(file=str(path), **row))
    args.out.parent.mkdir(exist_ok=True,parents=True)
    args.out.write_text(json.dumps(dict(bounds=bounds, frames=rows),indent=2))
    print(bounds, 'of',len(rows),'review',sum(r['review'] for r in rows),
          'uncertain',sum(r['incomplete_knees'] for r in rows))
    for r in rows:
        if r['evidence']:
            print(r['file'],r['evidence'])
    print(args.out)


if __name__ == '__main__':
    main()
