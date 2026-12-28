"""Compare repeats of a single figure and draw local joint charts."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw


def aligned(report):
    frames = report['frames']
    period = report['fps'] * 60 / report['bpm'] * report.get('beats', 4)
    if len(report['cycles']) > 1:
        period = float(np.median(np.diff([c[0] for c in report['cycles']])))
    result = []
    for i, frame in enumerate(frames):
        guide = dict(frame['guide'])
        donors = {}
        for side in 'lr':
            s,e,w = [side+k for k in 'sew']
            if w in guide or s not in guide:
                continue
            # Match visible directions, ignoring camera translation.
            candidates = []
            for offset in range(-len(report['cycles'])+1,len(report['cycles'])):
                if not offset:
                    continue
                for shift in range(-2,3):
                    j = round(i+period*offset)+shift
                    if not 0 <= j < len(frames):
                        continue
                    donor = frames[j]['guide']
                    if not all(k in donor for k in (s,e,w)) or any(
                            'swap' in x or 'jump' in x for x in frames[j]['flags']):
                        continue
                    delta = np.subtract(guide[s],donor[s])
                    costs = [np.linalg.norm(np.subtract(guide[k],donor[k])-delta)
                             for k in ('root','la','ra','lw','rw','le','re')
                             if k in guide and k in donor]
                    if len(costs)<4 or max(costs)>.105:
                        continue
                    if e in guide and np.linalg.norm(np.subtract(guide[e],donor[e])-delta)>.035:
                        continue
                    candidates.append((np.mean(costs)+abs(shift)*.006,j))
            if candidates:
                cost,j = min(candidates)
                if cost > .048:
                    continue
                donor = frames[j]['guide']
                parent = e if e in guide else s
                delta = np.subtract(guide[parent],donor[parent])
                for key in (e,w):
                    if key not in guide:
                        guide[key] = (donor[key]+delta).round(5).tolist()
                        donors[key] = j
        result.append(dict(guide=guide, inferred=donors, frame=i,
                           missing=[k for k in ('lw','rw','la','ra') if k not in guide]))
    return result


def smooth_arms(rows):
    """Low-pass shoulder-relative projections, keeping the measurements intact."""
    result = []
    for i, row in enumerate(rows):
        guide = dict(row['guide'])
        for key in ('le','lw','re','rw'):
            shoulder = key[0]+'s'
            if key not in guide or shoulder not in guide:
                continue
            samples, weights = [], []
            for offset, kernel in enumerate((1,4,6,4,1), -2):
                neighbour = rows[(i+offset)%len(rows)]
                g = neighbour['guide']
                if key in g and shoulder in g:
                    samples.append(np.subtract(g[key],g[shoulder]))
                    weights.append(kernel*(.15 if key in neighbour['inferred'] else 1))
            guide[key] = (np.average(samples,axis=0,weights=weights)+guide[shoulder]).round(5).tolist()
        result.append(dict(row,guide=guide))
    return result


def chart(report, rows, path):
    # A plot of coordinates only. No character pixels are created or modified.
    canvas=Image.new('RGB',(1200,600),'#192430')
    draw=ImageDraw.Draw(canvas)
    for i, item in enumerate(rows):
        g=item['guide']
        x,y=i%4*300,i//4*300
        def point(k):
            return (x+150+300*(g[k][0]-g['root'][0]),y+300*g[k][1])
        draw.line((x,y+275,x+299,y+275),fill='#536272')
        if 'root' not in g:
            continue
        if 'neck' in g:
            cx,cy=point('neck')
            h=report['lengths'].get('head',.25)*300
            draw.ellipse((cx-h/2,cy-h,cx+h/2,cy),outline='#caced9',width=2)
        for a,b in report['edges']:
            if a not in g or b not in g:
                continue
            color=('#c58bff' if b in item['inferred'] else '#fbb769' if b.startswith('r') and len(b)==2
                   else '#59deec' if len(b)==2 else 'white')
            draw.line([point(a),point(b)],fill=color,width=5)
            u,v=point(b)
            draw.ellipse((u-4,v-4,u+4,v+4),fill=color)
    canvas.save(path)


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('report',type=Path)
    cli.add_argument('--cycle',type=int,default=1)
    cli.add_argument('--samples',type=int,default=24)
    args=cli.parse_args()
    report=json.loads(args.report.read_text())
    cycles=report['cycles']
    if len(cycles)<2 or not 1<=args.cycle<=len(cycles):
        cli.error('Need multiple complete repetitions and a valid cycle number')
    length=cycles[1][0]-cycles[0][0]
    if not 1<=args.samples<=length:
        cli.error('Choose at most one sample per source frame')
    out=args.report.parent
    rows=aligned(report)
    start=cycles[args.cycle-1][0]
    selected = []
    for i in range(args.samples):
        target = start + round(i*length/args.samples)
        def penalty(j):
            alerts = report['frames'][j]['flags']
            return (len(rows[j]['missing']), any('jump' in f or 'swap' in f for f in alerts),
                    abs(j-target), len(rows[j]['inferred']))
        radius = min(1, (length//args.samples-1)//2)
        j = min(range(max(start,target-radius), min(start+length,target+radius+1)), key=penalty) if radius else target
        selected.append(dict(rows[j], target=target, flags=report['frames'][j]['flags']))
    selected = smooth_arms(selected)
    for prev, row in zip(selected[-1:]+selected[:-1], selected):
        row['travel'] = {key: round(float(np.linalg.norm(
            np.subtract(row['guide'][key],prev['guide'][key]))),4)
            for key in ('lw','rw','la','ra','root') if key in row['guide'] and key in prev['guide']}
    print('Peak travel including seam', {k:max(r['travel'].get(k,0) for r in selected)
          for k in ('lw','rw','la','ra','root')})
    for i in range(0,len(selected),8):
        chart(report,selected[i:i+8],out/f'guide-{i//8+1}.png')
    (out/'aligned.json').write_text(json.dumps(dict(frames=rows,selected=selected)))
    print('Inferred',sum(bool(r['inferred']) for r in rows),'unresolved',
          sum(bool(r['missing']) for r in rows),'selected unresolved',
          [r['frame'] for r in selected if r['missing']])


if __name__=='__main__':
    main()
