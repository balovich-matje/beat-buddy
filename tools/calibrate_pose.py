"""Fit a 2D character profile to annotated standing sprites. No sprite edits."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

if __package__:
    from .pose_test import EDGES
else:
    from pose_test import EDGES


def measure(points, size, bottom):
    p = {k: np.asarray(xy, dtype=float)/size for k, xy in points.items()}
    if any(xy.shape != (2,) or not np.all((xy >= 0) & (xy <= 1)) for xy in p.values()):
        raise ValueError('Expected in-canvas x,y pairs')
    values = {}
    for a,b in EDGES:
        if a in p and b in p:
            key = b[-1] if len(b) == 2 else b
            values.setdefault(key, []).append(float(np.linalg.norm(p[b]-p[a])))
    if not all(k in p for k in ('root','neck','crown','la','ra')):
        raise ValueError('Need root, neck, crown and both ankles')
    values['head'] = [float(p['neck'][1]-p['crown'][1])]
    values['ankle_y'] = [float(max(p['la'][1],p['ra'][1]))]
    values['sole_y'] = [bottom/size]
    return {k:float(np.median(v)) for k,v in values.items()}


def fit(rows):
    if len(rows) < 2:
        raise ValueError('Use at least two distinct upright poses')
    profile = {}
    for key in ('neck','nose','s','e','w','h','k','a','head','ankle_y','sole_y'):
        values = [row[key] for row in rows if key in row]
        if len(values)<2 or min(values)<=0 or max(values)>1:
            raise ValueError('Insufficient valid measurements for '+key)
        profile[key] = round(float(np.median(values)),6)
    if profile['ankle_y'] >= profile['sole_y']:
        raise ValueError('Ankles must be above the sole')
    return profile


def read(folder, path):
    result = {}
    for name, anchors in json.loads(path.read_text()).items():
        with Image.open(folder/name, formats=['PNG']) as im:
            if im.width != im.height or im.mode != 'RGBA':
                raise ValueError('Expected square RGBA sprites')
            box = im.getchannel('A').point(lambda v: 255 if v>150 else 0).getbbox()
            if not box:
                raise ValueError('Empty sprite')
            result[name] = measure(anchors,im.width,box[3])
    return result


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('pack',type=Path)
    cli.add_argument('anchors',type=Path)
    cli.add_argument('--check',type=Path)
    cli.add_argument('--out',type=Path,required=True)
    args=cli.parse_args()
    train=read(args.pack,args.anchors)
    profile=fit(list(train.values()))
    check=read(args.pack,args.check) if args.check else {}
    if train.keys() & check.keys():
        cli.error('Validation sprites must be separate')
    errors={name:{k:round(100*(v/profile[k]-1),2) for k,v in row.items()}
            for name,row in check.items()}
    args.out.mkdir(parents=True,exist_ok=True)
    (args.out/'profile.json').write_text(json.dumps(profile,indent=2))
    (args.out/'calibration.json').write_text(json.dumps(dict(
        training=train, validation=check, error_percent=errors),indent=2))
    print(profile,errors)


if __name__=='__main__':
    main()
