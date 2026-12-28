"""Screen a rendered short brown bob and pale suit for palette outliers."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image


def measure(tile):
    r,g,b,a = tile.astype(np.int32).transpose(2,0,1)
    opaque = a > 220
    y = np.where(opaque)[0]
    if not len(y):
        raise ValueError('Blank frame')
    height = y.max()-y.min()+1
    v = (np.arange(len(a))[:,None]-y.min())/height
    top = opaque & (v < .35)
    hair = top & (r < 155) & (r > 28) & (r >= g+3) & (g >= b-1) & (r-b > 5) & (100*(r-b) < 42*r)
    skin = opaque & (v < .5) & (r > 160) & (r-g > 20) & (g-b > 8) & ~hair
    armour = opaque & (v >= .5) & (r > 100) & (np.ptp(tile[:,:,:3],axis=2)<30)
    data = dict(coverage=float(hair.sum()/max(1,top.sum())),
                highlight=float(np.percentile(r[hair],95)) if hair.sum()>30 else None)
    for label, mask in [('skin',skin),('armour',armour)]:
        for key, channel in zip('rgb',(r,g,b)):
            data[label+'_'+key] = float(np.median(channel[mask])) if mask.sum()>30 else None
    return data


def compare(rows, baseline):
    limits = {}
    for key in rows[0]:
        values = [r[key] for r in rows[:baseline] if r[key] is not None]
        if len(values)<3:
            raise ValueError('Too few samples for '+key)
        mid = float(np.median(values))
        spread = max(.12 if key=='coverage' else 12., 4.5*np.median(np.abs(np.array(values)-mid)))
        limits[key] = [mid-spread,mid+spread]
    return [dict(frame=i, values=row,
                 review=[k for k,v in row.items() if v is None or not limits[k][0]<=v<=limits[k][1]])
            for i,row in enumerate(rows)]


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('atlas',type=Path)
    cli.add_argument('--baseline',type=int,required=True)
    cli.add_argument('--count',type=int,required=True)
    args = cli.parse_args()
    atlas = np.asarray(Image.open(args.atlas).convert('RGBA'))
    if atlas.shape[1]!=5120 or not 3<=args.baseline<=args.count<=16*(len(atlas)//320):
        cli.error('Expected a 16-column native atlas and valid baseline/count')
    rows = []
    for index in range(args.count):
        y,x = divmod(index,16)
        rows.append(measure(atlas[y*320:y*320+320,x*320:x*320+320]))
    report = compare(rows,args.baseline)
    args.atlas.with_name('materials.json').write_text(json.dumps(report,indent=2))
    print('Review candidates:',[r['frame'] for r in report if r['review']])


if __name__ == '__main__':
    main()
