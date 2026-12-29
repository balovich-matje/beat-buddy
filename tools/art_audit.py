"""Audit a full toolkit pack, including optional notebook and unplayed poses."""
import argparse
import hashlib
import json
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

if __package__:
    from .pose_widths import measure
else:
    from pose_widths import measure


def inspect(pixels, standing=410):
    alpha = pixels[:, :, 3]
    mask = (alpha >= 128).astype(np.uint8)
    if not mask.any():
        return dict(review=['empty'])
    x, y, w, h = cv2.boundingRect(mask)
    issues = []
    if min(x, y, mask.shape[0]-y-h, mask.shape[1]-x-w) < 2:
        issues.append('clipped')
    _, _, stats, _ = cv2.connectedComponentsWithStats(mask)
    detached = sorted(stats[1:, cv2.CC_STAT_AREA].tolist(), reverse=True)[1:]
    if sum(detached) >= 32:
        issues.append('detached pixels')
    # Detect light matte on a dark contour, not ordinary bright suit edges.
    gray = cv2.cvtColor(pixels, cv2.COLOR_RGBA2GRAY)
    dark = cv2.dilate(((gray < 80) & (alpha > 225)).astype(np.uint8),
                      np.ones((5,5), np.uint8))
    fringe = int(np.count_nonzero((dark > 0) & (gray > 210) & (alpha > 25) & (alpha < 165)))
    if fringe > 40:
        issues.append('light fringe')
    if y+h > 478 or y+h < 462:
        issues.append('foot line')
    return dict(review=issues, bottom=y+h, detached=sum(detached), fringe=fringe,
                **measure(alpha, standing))


def audit(folder):
    pack = json.loads((folder/'pack.json').read_text())
    skin = pack['skins'][0]
    files = [skin['frames'][p['id']] for p in pack['poses']]
    prefix = files[0].removesuffix('0.png')
    files.extend(prefix+x+'.png' for x in ('Dab','Ease','Center'))
    files += skin['footwork'] + skin.get('notebook', [])
    seen, rows = {}, []
    for i,name in enumerate(files):
        path = folder / name
        if path.is_symlink() or path.resolve().parent != folder.resolve():
            raise ValueError(name)
        with Image.open(path, formats=['PNG']) as im:
            if im.mode != 'RGBA' or im.size != (512,512) or im.is_animated:
                raise ValueError(name)
            pixels = np.array(im)
        row = inspect(pixels)
        if i >= 31:
            pixels[pixels[:,:,3] == 0] = 0
            key = hashlib.sha256(pixels.tobytes()).digest()
            if key in seen:
                row['review'].append(f'duplicate of {seen[key]}')
            seen[key] = name
        rows.append(dict(frame=i, file=name, **row))
    # Hair and bent knees vary across dances. Only compare like upright views.
    for group in [rows[207:211], rows[211:215], rows[215:219], rows[299:]]:
        upright = [r for r in group if r.get('height',0) >= 370]
        if len(upright) < 3:
            continue
        for metric, limit in [('height', .025), ('head', .08)]:
            ref = np.median([r[metric] for r in upright])
            for row in upright:
                if abs(row[metric]/ref-1) > limit:
                    row['review'].append(metric)
    return rows


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('pack', type=Path)
    cli.add_argument('--out', type=Path, default=Path('.build/art-audit.json'))
    args = cli.parse_args()
    rows = audit(args.pack)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(rows, indent=2))
    print(len(rows), 'frames,', sum(bool(r['review']) for r in rows), 'review candidates')
    for row in rows:
        if row['review']:
            print(row['file'], ', '.join(row['review']))
