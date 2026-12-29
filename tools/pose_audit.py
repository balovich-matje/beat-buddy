"""Suggest facing angles and flag width outliers using same-character reference poses."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

if __package__:
    from .pose_widths import measure, played, summarize
else:
    from pose_widths import measure, played, summarize


def head_signature(pixels, height):
    """Compare the upper silhouette and colour placement at a consistent scale."""
    import cv2
    alpha = pixels[:, :, 3]
    y, x = np.where(alpha > 150)
    if not len(y):
        raise ValueError("Blank sprite")
    top = y.min()
    center = round(float(np.median(x[y < top + .25 * height])))
    radius = round(.30 * height)
    patch = pixels[top:top + round(.38 * height)]
    patch = np.pad(patch, ((0,0), (radius,radius), (0,0)))[:, center:center+2*radius]
    patch = patch.astype(np.float32) / 255.
    patch[:, :, :3] *= patch[:, :, 3:]
    return cv2.resize(patch, (24,16), interpolation=cv2.INTER_AREA)


def predict(signature, references, labels, omit=None):
    """Each class competes once even if the library is mostly profiles."""
    distances = {}
    for i, angle in labels.items():
        if i == omit:
            continue
        for yaw, ref in ((angle, references[i]), (-angle, references[i][:,::-1])):
            if yaw == -180:
                yaw = 180
            distance = float(np.sqrt(np.mean(np.square(signature - ref))))
            distances[yaw] = min(distance, distances.get(yaw, np.inf))
    if len(distances) < 2:
        return None, 0.
    first, second = sorted(distances, key=distances.get)[:2]
    margin = 1 - distances[first] / max(1e-6, distances[second])
    if distances[first] > .24 or distances[second] < 1e-6:
        return None, 0.
    return first, round(margin, 3)


def flags(metrics, baseline):
    issues = []
    for name, limit in [('head', .1), ('torso', .20), ('calf', .15)]:
        target = baseline.get(name)
        value = metrics.get(name)
        if target and value and abs(value / target - 1) > limit:
            issues.append(name)
    return issues


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pack', type=Path)
    parser.add_argument('labels', type=Path)
    parser.add_argument('traces', nargs='+', type=Path)
    parser.add_argument('--standing', type=int, default=410)
    parser.add_argument('--out', type=Path, default=Path('.build/pose-audit'))
    args = parser.parse_args()
    labels = {int(i): angle for i, angle in json.loads(args.labels.read_text()).items()}
    if len(labels) < 3 or any(angle not in range(-180,181,45) for angle in labels.values()):
        parser.error("Supply at least three labelled footwork poses in 45 degree increments")
    if not 100 <= args.standing <= 512:
        parser.error("Invalid standing height")
    names = json.loads((args.pack/'pack.json').read_text())['skins'][0]['footwork']
    active = played(args.traces)
    signatures, measurements = {}, {}
    for i in sorted(active.union(labels)):
        if not 31 <= i < len(names)+31:
            parser.error(f'Unknown pose {i}')
        file = (args.pack / names[i-31]).resolve()
        if file.parent != args.pack.resolve():
            parser.error(f'Unexpected sprite path {file}')
        with Image.open(file) as im:
            if im.mode != 'RGBA' or im.size != (512,512):
                parser.error(f'{file}: expected 512px square RGBA')
            pixels = np.asarray(im)
        signatures[i] = head_signature(pixels, args.standing)
        measurements[i] = measure(pixels[:,:,3], args.standing)
    report, proposed = {}, dict(labels)
    for i in sorted(active):
        estimate, margin = predict(signatures[i], signatures, labels, omit=i)
        angle = labels.get(i)
        confident = estimate is not None and margin >= .2
        if angle is None and confident:
            proposed[i] = estimate
        heading = proposed.get(i)
        peers = [measurements[j] for j in labels if j != i and heading is not None
                 and abs(labels[j]) == abs(heading)]
        baseline = summarize(peers) if len(peers) >= 4 else {}
        issues = flags(measurements[i], baseline)
        if not baseline:
            issues.append('insufficient anchors')
        if not confident or estimate != heading:
            issues.append('facing')
        report[i] = dict(label=angle, estimate=estimate, margin=margin,
                         metrics=measurements[i], baseline=baseline, review=issues)
    args.out.mkdir(parents=True, exist_ok=True)
    (args.out/'audit.json').write_text(json.dumps(report, indent=2))
    (args.out/'proposed.json').write_text(json.dumps(proposed, indent=2))
    print(len(report), 'active poses,', len(proposed)-len(labels), 'new facing estimates,',
          sum(bool(item['review']) for item in report.values()), 'review candidates')


if __name__ == '__main__':
    main()
