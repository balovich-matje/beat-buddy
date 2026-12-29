"""Offline pose and travel audit. See native/MUSIC_TESTS.md."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image

if __package__:
    from .music_test import build, PRIVATE, ROOT, STYLES, timing
else:
    from music_test import build, PRIVATE, ROOT, STYLES, timing


def landmarks(image):
    """Silhouette proxies, measured once per sprite before travel and flipping."""
    y, x = np.where(np.asarray(image.getchannel('A')) >= 128)
    if not len(y):
        raise ValueError('Empty pose')
    height = int(y.max() - y.min() + 1)
    band = (y - y.min()) / height
    head = band < .32
    hips = (band >= .52) & (band < .64)
    if not hips.any():
        raise ValueError('Disconnected pose')
    return [x[head].mean() - 159.5, y[head].mean(), np.median(x[hips]) - 159.5,
            np.median(y[hips]), height, y.max(), np.median(x[y >= y.max()-3]) - 159.5]


def analyze(trace, atlas, facing, fps, toes=None):
    # Sample-and-hold. Interpolating the keys would hide short-lived poses.
    t = np.arange(trace[0, 0], trace[-1, 0], 1000 / fps)
    sample = trace[np.searchsorted(trace[:, 0], t, side='right') - 1]
    ids = sample[:, 1].astype(int)
    sign = 1 - 2 * sample[:, 2]
    active = sample[:, 7] > 0
    valid = active[1:] & active[:-1]
    scale = 100 / atlas[0, 4]
    xy = atlas[ids].copy()
    xy[:, [0, 2, 6]] *= sign[:, None]
    xy[:, [0, 2, 6]] += sample[:, 3:4] * 200
    xy[:, [1, 3, 5]] -= sample[:, 4:5] * 200
    xy *= scale
    yaw = sign * [facing.get(str(i), np.nan) for i in ids]
    turn = abs((np.diff(yaw) + 180) % 360 - 180)
    delta = np.diff(xy, axis=0)
    head = np.linalg.norm(delta[:, :2], axis=1)
    hips = np.linalg.norm(delta[:, 2:4], axis=1)
    change = (np.diff(ids) != 0) | (np.diff(sign) != 0)
    events = []

    def record(kind, i, j, value):
        events.append(dict(kind=kind, ms=round(t[j]), start=round(t[i]),
                           poses=[int(ids[i]), int(ids[j])], value=round(float(value), 2),
                           beat=round(float(sample[j, 5]), 3)))

    # The glide exchanges support every two beats. Sample each drawing
    # at mid-hold so easing through the transfer does not count as a slip.
    if toes:
        beat = sample[:, 5]
        stride = np.floor(beat / 2)
        boundaries = np.r_[0, np.flatnonzero(np.diff(stride)) + 1, len(beat)]
        for a, b in zip(boundaries, boundaries[1:]):
            if not active[a:b].all() or ids[b-1] != 210 or ids[a] not in (207, 217):
                continue
            positions = []
            # Older traces use four drawings, revised glides use six.
            slots = 1 + int(np.count_nonzero(np.diff(ids[a:b])))
            if slots not in (4,6):
                continue
            for slot in range(slots):
                phase = beat[a:b] - 2 * stride[a] - (slot + .5) * 2 / slots
                j = a + int(np.argmin(abs(phase)))
                toe = toes.get(str(ids[j]))
                if toe is None or abs(phase[j-a]) > .12:
                    break
                positions.append((sample[j, 3] * 200 + sign[j] * toe * 180 / 512) * scale)
            if len(positions) == slots and np.ptp(positions) > 2:
                record('support drift', a, b-1, np.ptp(positions))
        backward = np.diff(sample[:, 3]) * np.where(
            (beat[:-1] // 8) % 2 == 0, -1, 1)
        same_phrase = np.diff(beat // 8) == 0
        for j in np.flatnonzero(valid & same_phrase & (backward > .00001)):
            record('travel reversal', j, j+1, backward[j] * 200 * scale)

    # Only count sustained near-ground contacts within a single held drawing.
    # A new drawing may transfer weight to the other foot.
    grounded = active & (abs(xy[:, 5] - atlas[0, 5] * scale) <= 1.5)
    edges = np.r_[0, np.flatnonzero(change | (np.diff(grounded) != 0)) + 1, len(t)]
    for a, b in zip(edges, edges[1:]):
        if grounded[a] and b-a >= 2:
            foot = xy[a:b, 6]
            if np.ptp(foot) > 2:
                record('contact travel', a, b-1, np.ptp(foot))
    for name, values, limit in [('turn', turn, 89), ('head shift', head, 12),
                                ('hip shift', hips, 8), ('height change', abs(delta[:, 4]), 12)]:
        for i in np.flatnonzero(valid & (values > limit)):
            record(name, i, i+1, values[i])
    for i in np.flatnonzero(change[1:] & change[:-1] & valid[1:] & valid[:-1]):
        record('single frame', i, i+1, 1000/fps)
    # Match distinct pose runs, including repeated visits to the same pose.
    raw_keys = np.r_[True, np.any(np.diff(trace[:, [1, 2, 7]], axis=0), axis=1)]
    runs = np.cumsum(raw_keys)
    seen = np.unique(runs[np.searchsorted(trace[:, 0], t, side='right') - 1])
    skipped = np.count_nonzero(raw_keys & (trace[:, 7] > 0) & ~np.isin(runs, seen) &
                               (trace[:, 0] < t[-1]))
    # Count occupied display time, including holds. Collapse both back views.
    known = active & np.isfinite(yaw)
    directions = yaw % 360
    boundaries = np.r_[0, np.flatnonzero((np.diff(directions) != 0) |
                                         ~known[1:] | ~known[:-1]) + 1, len(t)]
    runs_ms = np.diff(boundaries)[known[boundaries[:-1]]] * 1000 / fps
    angles, samples = np.unique(directions[known], return_counts=True)
    coverage = dict(poses=int(len(np.unique(ids[active]))),
                    unknown=int(sum(active & ~known)),
                    angle_ms={str(int(k)): round(int(n)*1000/fps) for k,n in zip(angles,samples)},
                    longest_ms=round(float(max(runs_ms, default=0))),
                    dominant_share=round(float(max(samples, default=0))/max(1,int(sum(known))),4))
    sample[:, 0] = t.round()
    return dict(frames=len(t), changes=int(sum(valid & change)), skipped=int(skipped),
                annotated=int(sum(valid & change & np.isfinite(turn))),
                coverage=coverage, events=events), sample


def beat_audit(frames, style, label):
    """Compare the detector, style clock and rendered accents independently."""
    start, end = 1000 * label['from'], 1000 * label['to']
    period = 60000 / label['bpm']
    anchor = label['phase_ms']
    grid = np.arange(anchor + np.ceil((start-anchor)/period)*period, end, period)
    if start < 0 or end > frames[-1, 0] + 34 or not len(grid):
        raise ValueError('Beat reference outside sampled track or empty')
    live = (frames[1:, 7] > 0) & (frames[:-1, 7] > 0)

    def score(edges):
        times = frames[1:, 0][edges & live]
        times = times[(times >= start) & (times < end)]
        return dict(count=len(times), **timing(times, grid, period))

    result = dict(start=label['from'], expected=len(grid),
                  input_clock=score(np.diff(np.floor(frames[:, 6])) > 0),
                  style_clock=score(np.diff(np.floor(frames[:, 5])) > 0))
    poses = frames[:, 1].astype(int)
    if style in ('Metal', 'Headbanging'):
        down = poses == (199 if style == 'Metal' else 143)
        result['impact'] = score(down[1:] & ~down[:-1])
    elif style == 'Dab':
        # Side changes mark the hit even when the hair follow-through is absent.
        result['impact'] = score(np.diff((poses-95)//4) != 0)
    return result


def review(path, rows):
    # Use the actual sampled keys at their original cadence, including holds.
    html = """<!doctype html><meta charset=utf-8><title>Motion review</title>
<style>body{background:#15171c;color:#eee;font:16px system-ui;margin:3rem}
canvas{background:#252932;display:block}button,select{padding:.6rem}</style>
<h2>Motion review</h2><select id="pick"></select>
<button id="pause">Pause / play</button><button id="step">Next frame</button>
<canvas width="320" height="320"></canvas><pre></pre>
<script>const rows=DATA, img=new Image(),ctx=document.querySelector('canvas').getContext('2d');
const pick=document.querySelector('#pick'),pause=document.querySelector('#pause'),step=document.querySelector('#step');
if(!rows.length)document.querySelector('pre').textContent='No review candidates';
let n=0,playing=true,last=0;
rows.forEach(r=>pick.add(new Option(r.name)));
pick.onchange=()=>{n=0;last=0};
pause.onclick=()=>playing=!playing;
step.onclick=()=>{playing=false;n++};
function tick(now){
 const r=rows[pick.selectedIndex];if(!r)return;
 if(playing && last)n+=(now-last)*r.fps/1000;last=now;
 const [ms,id,flip,x,y,beat]=r.frames[Math.floor(n)%r.frames.length];
 ctx.clearRect(0,0,320,320);ctx.save();ctx.translate(160+x*200,160-y*200);
 ctx.scale(flip?-1:1,1);ctx.drawImage(img,id%16*320,Math.floor(id/16)*320,320,320,-160,-160,320,320);
 ctx.restore();document.querySelector('pre').textContent=ms+' ms   pose '+id+(flip?' mirrored':'')+'   beat '+beat;
 requestAnimationFrame(tick)}
img.onload=()=>requestAnimationFrame(tick);img.src='atlas.png';</script>"""
    path.write_text(html.replace('DATA', json.dumps(rows)), encoding='utf8')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pack', type=Path)
    parser.add_argument('--track', type=Path)
    parser.add_argument('--baseline', type=Path, help='Previous summary.json from the same inputs')
    parser.add_argument('--styles', nargs='+', choices=STYLES + ["Jumpstyle2"], default=STYLES)
    parser.add_argument('--facing', type=Path)
    parser.add_argument('--toes', type=Path, help='Unmirrored toe X offsets on a 512 px canvas')
    parser.add_argument('--out', type=Path, default=ROOT/'.build/motion')
    args = parser.parse_args()
    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    facing = json.loads(args.facing.read_text()) if args.facing else {}
    toes = json.loads(args.toes.read_text()) if args.toes else None
    if toes:
        skin = json.loads((args.pack/'pack.json').read_text())['skins'][0]
        toes = {k: v * skin.get('scale', 1) for k, v in toes.items()}
    exe = build()
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen')
    subprocess.run([exe, '--atlas', args.pack, out/'atlas.png'], check=True, env=env)
    with Image.open(out/'atlas.png') as image:
        count = {13: 207, 14: 219, 15: 227, 16: 243, 17: 267, 19: 299}[image.height // 320]
        env["BEATBUDDY_FRAMES"] = str(count)
        atlas = np.array([landmarks(image.crop((x, y, x+320, y+320)))
                          for i in range(count) for x, y in [(i%16*320, i//16*320)]])
    reports, clips, failures, summary = {}, [], [], {}
    baseline = json.loads(args.baseline.read_text()) if args.baseline else {}
    with tempfile.TemporaryDirectory() as tmp:
        cases = {str(b): ['--grid', str(b)] for b in (95, 132, 175, 195)}
        references = {}
        if args.track:
            labels = PRIVATE/'labels.json'
            if labels.exists():
                key = hashlib.sha256(args.track.read_bytes()).hexdigest()
                for label in json.loads(labels.read_text()).get(key, []):
                    if label['kind'] in ('head', 'metal'):
                        references[(label['from'], label['to'], label['bpm'], label['phase_ms'])] = label
            pcm = Path(tmp)/'track.raw'
            subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-i', args.track,
                            '-ac', '1', '-ar', '48000', '-f', 'f32le', pcm], check=True)
            cases = {'live': [pcm, '0', '768', '0.5']}
        for case, params in cases.items():
            for style in args.styles:
                if style == 'Jumpstyle2' and count < 267:
                    parser.error('Jumpstyle 2 tests require at least a 267-frame pack')
                index = (STYLES + ["Jumpstyle2"]).index(style)
                data = subprocess.check_output([exe, '--motion', str(index), *params], env=env)
                trace = np.loadtxt(io.BytesIO(data), ndmin=2)
                if (len(trace) < 5 or trace.shape[1] != 9 or not np.isfinite(trace).all()
                        or np.any(np.diff(trace[:, 0]) <= 0) or np.any((trace[:, 1] < 0) | (trace[:, 1] >= count))):
                    raise ValueError('Invalid or short motion trace')
                (out/f'{case}-{style}.txt').write_bytes(data)
                for fps in (30, 60):
                    key = f'{case} {style} {fps}fps'
                    result, frames = analyze(trace, atlas, facing, fps,
                                             toes if count >= 219 and style == "Shuffle" else None)
                    if case != 'live' and style in ('Headbanging', 'Metal'):
                        period = 60000 / int(case)
                        down = frames[:, 1] == (143 if style == 'Headbanging' else 199)
                        hits = frames[np.flatnonzero(np.diff(down.astype(int)) == 1)+1, 0]
                        score = timing(hits, np.arange(8, 136)*period, period)
                        result['accents'] = score
                        # The clock latches just before each beat. Report edge
                        # latency separately from steady-state accent failures.
                        interior = hits[(hits >= 8.5*period) & (hits < 135.5*period)]
                        steady = timing(interior, np.arange(9, 136)*period, period)
                        result['steady'] = steady
                        if steady['missed'] or steady['extra'] or steady['median_ms'] > 50:
                            failures.append(key)
                    if references:
                        result['beats'] = [beat_audit(frames, style, ref) for ref in references.values()]
                    reports[key] = result
                    events = result['events']
                    if count >= 219 and style == 'Shuffle':
                        # Review a full left/right cycle even on a clean run.
                        active = np.flatnonzero((frames[:, 7] > 0) & (frames[:, 5] >= 24))
                        if len(active):
                            start = active[0]
                            stop = np.flatnonzero(frames[start:, 5] >= frames[start, 5] + 32)
                            length = min(int(stop[0]) if len(stop) else 24*fps, 24*fps)
                            clips.append(dict(name=f"{key} / glide and pivots",
                                              frames=frames[start:start+length, :6].round(5).tolist(),
                                              fps=fps))
                    counts = {}
                    for kind in sorted({e['kind'] for e in events}):
                        group = [e for e in events if e['kind'] == kind]
                        counts[kind] = len(group)
                        top = max(group, key=lambda e: e['value'])
                        center = top['ms']
                        window = frames[abs(frames[:, 0]-center) <= 850, :6]
                        clips.append(dict(name=f"{key} / {kind} {top['value']} at {center} ms",
                                          frames=window.round(5).tolist(), fps=fps))
                    summary[key] = dict(counts, changes=result['changes'], skipped=result['skipped'],
                                        annotated=result['annotated'])
                    for window in result.get('beats', []):
                        for name in ('input_clock', 'style_clock', 'impact'):
                            if name in window:
                                for metric, value in window[name].items():
                                    summary[key][f"{window['start']}s {name} {metric}"] = value
                    if 'accents' in result:
                        summary[key].update(result['accents'])
                    print(key, result['changes'], 'changes,', result['skipped'], 'skipped', counts)
    (out/'report.json').write_text(json.dumps(reports, indent=2))
    (out/'summary.json').write_text(json.dumps(summary, indent=2))
    if args.baseline:
        if baseline.keys() != summary.keys():
            raise ValueError('Baseline cases differ')
        for key, new in summary.items():
            old = baseline[key]
            for field in sorted(old.keys() | new.keys()):
                if old.get(field, 0) != new.get(field, 0):
                    print('Changed', key, field, old.get(field, 0), '->', new.get(field, 0))
    review(out/'review.html', clips)
    print(out/'review.html')
    if failures:
        raise SystemExit('Grid accent failures: ' + ', '.join(failures))


if __name__ == '__main__':
    main()
