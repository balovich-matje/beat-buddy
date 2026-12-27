"""Offline pose measurements for a single dancer. See native/MUSIC_TESTS.md."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SIDES = 'lr'
PARTS = 'sewhka'
KEYS = ['root', 'neck', 'nose'] + [s+k for s in SIDES for k in PARTS]
EDGES = [('root', 'neck'), ('neck', 'nose')] + [
    (a if len(a) > 1 else s+a, s+b) for s in SIDES
    for a, b in [('neck','s'), ('s','e'), ('e','w'), ('root','h'), ('h','k'), ('k','a')]]


def angle(a, b, c):
    u, v = a-b, c-b
    length = np.linalg.norm(u)*np.linalg.norm(v)
    if length < .001:
        return None
    return round(float(np.degrees(np.arccos(np.clip(u@v/length, -1, 1)))), 1)


def inspect(people, threshold):
    flags = []
    if len(people) != 1:
        return {}, ['missing dancer' if not people else 'multiple dancers']
    pts = {k: np.array(v[:2]) for k, v in people[0].items()
           if k in KEYS and v[2] >= threshold}
    missing = [k for k in KEYS if k not in pts]
    if missing:
        flags.append('uncertain ' + ' '.join(missing))
    return pts, flags


def bends(pts):
    return {s: angle(*(pts[s+k] for k in 'hka')) for s in SIDES
            if all(s+k in pts for k in 'hka')}


def transitions(prev, pts, height):
    flags = []
    for limb in ('ew', 'ka'):
        names = [s+k for s in SIDES for k in limb]
        if all(k in prev and k in pts for k in names):
            def cost(flip):
                return sum(np.linalg.norm(pts[k]-prev[('r' if k[0]=='l' else 'l')+k[1] if flip else k])
                           for k in names)
            if cost(False) - cost(True) > height*.25:
                flags.append('possible side swap ' + limb)
    return flags


def guide(pts, origin, scale, lengths):
    # Project each observed direction into a fixed-length 2D chain.
    # This is a diagram, not 3D reconstruction or a pose confidence score.
    if 'root' not in pts:
        return {}
    reach = lengths['k'] + lengths['a']
    anchor = np.array([.5, lengths.get('ankle_y', .93)-reach])
    out = {'root': anchor + (pts['root']-origin)*(reach/.57)/scale}
    for a, b in EDGES:
        if a not in out or b not in pts:
            continue
        delta = pts[b]-pts[a]
        norm = np.linalg.norm(delta)
        # Paired hip and shoulder markers collapse in a side view. A
        # unit vector here would turn tiny tracking noise into a full swing.
        if b in ('ls','rs','lh','rh'):
            extent = .18 if b.endswith('s') else .12
            out[b] = out[a]+delta*lengths[b[1]]/max(norm,extent*scale)
            continue
        if norm < .02*scale:
            continue
        out[b] = out[a]+delta*lengths[b[-1] if len(b)==2 else b]/norm
    return out


def calibrate_floor(frames, lengths):
    # Use a single vertical translation for the entire take. Pinning
    # individual drawings to the floor would erase real lift and hide drift.
    contacts = [max(f['guide'][s+'a'][1] for s in f['near_floor']
                    if s+'a' in f['guide'])
                for f in frames if any(s+'a' in f['guide'] for s in f['near_floor'])]
    if not contacts:
        raise ValueError('Cannot register guide without ankle contacts')
    dy = lengths['ankle_y']-float(np.median(contacts))
    for f in frames:
        for xy in f['guide'].values():
            xy[1] = round(xy[1]+dy,5)
        f['contact_error'] = {s:round(f['guide'][s+'a'][1]-lengths['ankle_y'],5)
                              for s in f['near_floor'] if s+'a' in f['guide']}


def continuity(frames, fps, lengths):
    # Measure projected endpoint changes relative to limb reach. Avoid
    # bridging occlusions, or interpreting a fast kick as proof of a swap.
    for prev, f in zip(frames, frames[1:]):
        speeds = {}
        for joint in ('la','ra','lw','rw'):
            if any(joint not in x['guide'] for x in (prev,f)):
                continue
            reach = lengths['k']+lengths['a'] if joint.endswith('a') else lengths['e']+lengths['w']
            delta = np.subtract(f['guide'][joint],prev['guide'][joint])
            speeds[joint] = round(float(np.linalg.norm(delta)*fps/reach),3)
            if speeds[joint] > 18:
                f['flags'].append('check jump '+joint)
        f['reach_per_second'] = speeds


def corrections(samples, edits):
    # Never silently select one of several dancers or invent missing joints.
    output = list(samples)
    for key, changes in edits.items():
        i = int(key)
        if not 0 <= i < len(samples) or len(samples[i]) != 1:
            raise ValueError('Expected one dancer at frame '+key)
        person = dict(samples[i][0])
        for joint, xy in changes.items():
            if joint not in KEYS:
                raise ValueError('Unknown joint '+joint)
            if xy is None:
                person.pop(joint,None)
            elif len(xy)==2 and all(isinstance(v,(int,float)) and 0<=v<=1 for v in xy):
                person[joint] = [*xy,1.]
            else:
                raise ValueError('Invalid coordinates at frame '+key)
        output[i] = [person]
    return output


def band(values):
    return np.percentile(values, [5, 50, 95]).round(3).tolist() if values else None


def coords(pts):
    return {k: v.round(5).tolist() for k,v in pts.items()}


def analyze(samples, fps, bpm, beats, keys, threshold, lengths):
    if not samples:
        raise ValueError('No frames')
    points, flags = zip(*(inspect(p, threshold) for p in samples))
    roots = [p['root'] for p in points if 'root' in p]
    ankles = [p[s+'a'][1] for p in points for s in SIDES if s+'a' in p]
    noses = [p['nose'][1] for p in points if 'nose' in p]
    if not roots or not ankles or not noses:
        raise ValueError('No usable body scale. Check the crop and confidence.')
    floor = np.percentile(ankles, 95)
    scale = floor - np.median(noses)
    if scale <= .05:
        raise ValueError('Dancer too small')
    origin = np.median(roots, axis=0)
    frames = []
    for i, p in enumerate(points):
        beat = i*bpm/(60*fps)
        warnings = flags[i]
        if i:
            warnings.extend(transitions(points[i-1], p, scale))
        knees = bends(p)
        low = [s for s in SIDES if s+'a' in p and floor-p[s+'a'][1] <= .05*scale]
        speed = {}
        for s in SIDES:
            w = s+'w'
            if i and w in p and w in points[i-1]:
                speed[s] = round(float(np.linalg.norm(p[w]-points[i-1][w])/scale*fps), 2)
        frames.append(dict(frame=i, ms=round(1000*i/fps, 2), beat=round(beat, 4),
                           points=coords(p), guide=coords(guide(p, origin, scale, lengths)),
                           knees=knees, near_floor=low, wrist_speed=speed, flags=warnings))
    # Keep every repeat separate. Averaging anatomically ambiguous limbs can
    # manufacture a pose the performer never held.
    if 'ankle_y' in lengths:
        calibrate_floor(frames, lengths)
        continuity(frames, fps, lengths)
    groups = []
    for i in range(int(len(samples)*bpm/(60*fps*beats)+1e-6)):
        ids = [round((i*beats+j/keys)*60*fps/bpm) for j in range(beats*keys)]
        if max(ids) >= len(samples) or len(set(ids)) != len(ids):
            raise ValueError('Requested guide density exceeds source cadence')
        groups.append(ids)
    if not groups:
        raise ValueError('Select at least one complete cycle')
    stats = dict(coverage={k:sum(k in p for p in points) for k in KEYS},
                 floor_y=float(floor), scale=float(scale),
                 torso={k:band([float((floor-p[k][1])/scale) for p in points if k in p])
                        for k in ('root','neck')},
                 planted_knee=band([f['knees'][s] for f in frames for s in f['near_floor']
                                    if f['knees'].get(s) is not None]),
                 flagged=sum(bool(f['flags']) for f in frames))
    if 'ankle_y' in lengths:
        stats['ankle_error'] = band([v for f in frames for v in f['contact_error'].values()])
        stats['endpoint_jumps'] = sum(any('check jump' in w for w in f['flags']) for f in frames)
    return dict(stats=stats, frames=frames, cycles=groups, edges=EDGES, fps=fps, bpm=bpm)


def scan(exe, folder):
    data = subprocess.check_output([exe, folder], text=True)
    return [json.loads(line) for line in data.splitlines()]


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('source', type=Path)
    cli.add_argument('--start', type=float, required=True)
    cli.add_argument('--seconds', type=float, required=True)
    cli.add_argument('--bpm', type=float, required=True)
    cli.add_argument('--fps', type=int, default=50)
    cli.add_argument('--beats', type=int, default=4)
    cli.add_argument('--keys', type=int, default=8)
    cli.add_argument('--crop', required=True, help='square size,x,y in video pixels')
    cli.add_argument('--threshold', type=float, default=.3)
    cli.add_argument('--out', type=Path, default=ROOT/'.build/poses')
    cli.add_argument('--lengths', type=Path)
    cli.add_argument('--edits', type=Path)
    args = cli.parse_args()
    side, x, y = map(int, args.crop.split(','))
    if (min(side, args.fps, args.bpm, args.seconds, args.keys, args.beats) <= 0 or
            min(x,y,args.start) < 0 or not 0 < args.threshold <= 1):
        cli.error('Invalid crop, timing or confidence')
    lengths = dict(neck=.17,nose=.14,s=.08,e=.11,w=.10,h=.045,k=.155,a=.15)
    if args.lengths:
        lengths.update(json.loads(args.lengths.read_text()))
        if not all(type(v) in (int,float) and 0<v<=1 for v in lengths.values()):
            cli.error('Profile dimensions must be fractions of the canvas')
    out = args.out.resolve()
    out.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        tmp = Path(tmp)
        exe = tmp/'scan'
        subprocess.run(['swiftc', ROOT/'tools/pose_scan.swift','-o',exe], check=True)
        subprocess.run(['ffmpeg','-nostdin','-v','error','-ss',str(args.start),
                        '-i',args.source.resolve(),'-t',str(args.seconds),'-an','-vf',
                        f'crop={side}:{side}:{x}:{y},fps={args.fps},scale=512:512',
                        '-start_number','0',tmp/'%06d.png'], check=True)
        samples = scan(exe,tmp)
        edits = json.loads(args.edits.read_text()) if args.edits else {}
        report = analyze(corrections(samples,edits),args.fps,args.bpm,args.beats,args.keys,args.threshold,lengths)
        report.update(edits=edits, start=args.start, crop=args.crop, lengths=lengths, threshold=args.threshold)
        import base64
        import io
        previews = []
        for i in range(len(samples)):
            buf = io.BytesIO()
            with Image.open(tmp/f'{i:06d}.png') as im:
                im.convert('RGB').save(buf,'JPEG',quality=83)
            previews.append(base64.b64encode(buf.getvalue()).decode())
        view = Path(__file__).with_name('pose_review.html').read_text()
        (out/'review.html').write_text(view.replace('/*REPORT*/', json.dumps(report))
                                        .replace('/*IMAGES*/',json.dumps(previews)))
        (out/'raw.json').write_text(json.dumps(samples))
        (out/'report.json').write_text(json.dumps(report))
        print(report['stats'], out/'review.html')


if __name__ == '__main__':
    main()
