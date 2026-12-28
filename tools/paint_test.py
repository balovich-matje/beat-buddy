"""Measure a short, silent, real-time Qt overlay run against native replay."""
import argparse
import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

if __package__:
    from .music_test import ROOT, STYLES, build
else:
    from music_test import ROOT, STYLES, build


def compare(paint, expected, centers):
    # Keep nanosecond precision until subtracting. A paint may repeat an
    # update or represent several coalesced requests.
    tick, start, end, update, blocks, pose, flip, active, beat, x, y = paint.T
    gaps = np.diff(end) / 1e6
    if len(gaps) == 0 or np.any(gaps <= 0) or np.any(start < tick) or np.any(end < start):
        raise ValueError('Invalid paint timestamps')
    if np.any(np.diff(blocks) < 0) or np.any(np.diff(update) < 0):
        raise ValueError('Nonmonotonic input')
    # Compare at the last complete audio callback, not the end of painting.
    index = np.searchsorted(expected[:, 0], blocks * 16, side='right') - 1
    valid = (index >= 0) & (blocks * 16 <= expected[-1, 0]) & (active > 0)
    ref = expected[index.clip(min=0)]
    valid &= ref[:, 7] > 0
    if not valid.any():
        raise ValueError('No active overlap with replay')
    mismatch = valid & ((pose != ref[:, 1]) | (flip != ref[:, 2]))
    # Compare entire pose runs. A 16 ms transition offset does not count
    # as missing the pose if it appeared elsewhere in the same run.
    runs = np.cumsum(np.r_[True, np.any(np.diff(expected[:, [1, 2, 7]], axis=0), axis=1)])
    observed = runs[index[valid & ~mismatch]]
    covered = ((expected[:, 0] >= blocks[0]*16) & (expected[:, 0] <= blocks[-1]*16)
               & (expected[:, 7] > 0))
    absent = np.setdiff1d(runs[covered], observed)
    # Same drawing and orientation should translate rigidly. Compare
    # bounding-box centers in logical units per 100 px overlay height.
    held = ((np.diff(pose) == 0) & (np.diff(flip) == 0) &
            (active[1:] > 0) & (active[:-1] > 0))
    delta = np.diff(centers - 100 * np.column_stack([x, -y]), axis=0)
    error = np.linalg.norm(delta, axis=1)
    moving = (active[1:] > 0) & (active[:-1] > 0)
    flags = []
    for name, mask in [('active paint gap', moving & (gaps > 24)),
                       ('audio activation gap', (np.diff(active) > 0) & (gaps > 24)), ('coalesced update', np.diff(update) > 1),
                       ('translation error', held & (error > 1.5))]:
        for i in np.flatnonzero(mask):
            flags.append(dict(kind=name, frame=int(i+1), ms=round((end[i+1]-end[0])/1e6, 2),
                              gap_ms=round(gaps[i], 2), error=round(error[i], 2) if held[i] else None))
    for run in absent:
        j = np.flatnonzero(runs == run)[0]
        i = int(np.searchsorted(blocks * 16, expected[j, 0]))
        flags.append(dict(kind='no matching paint during replay pose', frame=i,
                          ms=round((end[i]-end[0])/1e6, 2), pose=int(expected[j, 1])))
    def stats(values):
        return dict(zip(('median', 'p95', 'max'), np.percentile(values, [50, 95, 100]).round(3).tolist()))
    return dict(paints=len(paint), interval_ms=stats(gaps),
                first_active_ms=round(end[np.flatnonzero(active)[0]]/1e6, 2),
                active_interval_ms=stats(gaps[moving]) if moving.any() else None,
                active_gaps=int(sum(moving & (gaps > 24))), paint_ms=stats((end-start)/1e6),
                queue_ms=stats((start-tick)/1e6), active_compared=int(valid.sum()),
                pose_disagreements=int(mismatch.sum()), unmatched_runs=len(absent),
                coalesced=int(np.maximum(np.diff(update)-1, 0).sum()),
                held_translation_error=stats(error[held]) if held.any() else None,
                events=flags)


def inspect(folder, expected):
    paint = np.loadtxt(folder/'paint.csv', delimiter=',', skiprows=1, ndmin=2)
    centers = []
    for i in range(len(paint)):
        with Image.open(folder/f'{i}.png') as im:
            box = im.getchannel('A').point(lambda v: 255 if v >= 128 else 0).getbbox()
            if not box:
                raise ValueError(f'Empty dancer image at paint {i}')
            centers.append([(box[0]+box[2])*50/im.height, (box[1]+box[3])*50/im.height])
    report = compare(paint, expected, np.array(centers))
    (folder/'report.json').write_text(json.dumps(report, indent=2))
    # Replay using recorded completion times. Browser scheduling may skip
    # drawings, so expose every PNG through the slider as well.
    data = np.column_stack([(paint[:, 2]-paint[0, 2])/1e6, paint[:, 5:7], paint[:, 8]]).round(3)
    page = """<!doctype html><meta charset=utf-8><title>Overlay paint review</title>
<style>body{background:#181a20;color:#eee;font:16px system-ui;margin:3rem}
img{display:block;background:#272931;margin:1em 0}input{width:55vw}button{padding:.6rem}</style>
<h2>Overlay paint review</h2><img><button>Play / pause</button>
<input type=range min=0 value=0><pre></pre><select><option value=0>Start</option></select>
<script>
const rows=ROWS, events=EVENTS, get=x=>document.querySelector(x), slider=get('input');
slider.max=rows.length-1;
const images=rows.map((_,i)=>{let img=new Image();img.src=i+'.png';return img});
for(const e of events)get('select').add(new Option(e.kind+' at '+e.ms+' ms',e.frame));
let i=0,playing=false,base=0;
function draw(n){i=n;slider.value=i;get('img').src=images[i].src;
const [ms,pose,flip,beat]=rows[i];
get('pre').textContent='Paint '+i+'   '+ms+' ms   pose '+pose+(flip?' mirrored':'')+'   beat '+beat;}
function seek(n){playing=false;draw(+n)}
slider.oninput=()=>seek(slider.value);
get('select').onchange=e=>seek(e.target.value);
get('button').onclick=()=>{playing=!playing;base=performance.now()-rows[i][0]};
function tick(t){if(playing){let j=i;while(j+1<rows.length&&rows[j+1][0]<=t-base)j++;
if(j!==i)draw(j);if(j===rows.length-1){base=t;draw(0)}}requestAnimationFrame(tick)}
draw(0);requestAnimationFrame(tick);
</script>"""
    (folder/'review.html').write_text(page.replace('ROWS', json.dumps(data.tolist()))
                                     .replace('EVENTS', json.dumps(report['events'])))
    return report


STYLES = STYLES + ["Jumpstyle2"]

def main():
    app = ROOT/'.build/preview/BeatBuddy'
    if sys.platform == 'darwin':
        app = app.with_suffix('.app')/'Contents/MacOS/BeatBuddy'
    elif os.name == 'nt':
        app = app.with_suffix('.exe')
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pack', type=Path)
    parser.add_argument('track', type=Path)
    parser.add_argument('--app', type=Path, default=app)
    parser.add_argument('--start', type=float, default=0)
    parser.add_argument('--seconds', type=int, choices=range(2, 31), default=12)
    parser.add_argument('--style', choices=STYLES, default='Shuffle')
    args = parser.parse_args()
    if args.start < 0 or not args.app.is_file():
        parser.error('Build the preview app and specify a nonnegative start time')
    exe = build()
    pack = args.pack.resolve()
    skin = json.loads((pack/'pack.json').read_text())['skins'][0]
    count = 31 + len(skin['footwork'])
    if count not in (207, 219, 227, 243, 267, 299):
        parser.error('Expected 207, 219, 227, 243, 267 or 299 frames in first skin')
    if args.style == 'Jumpstyle2' and count < 267:
        parser.error('Jumpstyle 2 tests require at least a 267-frame pack')
    parent = ROOT/'.build/paint'
    parent.mkdir(parents=True, exist_ok=True)
    folder = Path(tempfile.mkdtemp(dir=parent))/'frames'
    style = str(STYLES.index(args.style))
    with tempfile.TemporaryDirectory() as tmp:
        pcm = Path(tmp)/'source.f32'
        subprocess.run(['ffmpeg', '-nostdin', '-loglevel', 'error', '-ss', str(args.start),
                        '-i', args.track, '-t', str(args.seconds), '-ac', '1', '-ar', '48000',
                        '-f', 'f32le', pcm], check=True)
        data = subprocess.check_output([exe, '--motion', style, pcm, '0', '768', '.5'],
                                       env=dict(os.environ, QT_QPA_PLATFORM='offscreen',
                                                BEATBUDDY_FRAMES=str(count)))
        expected = np.loadtxt(io.BytesIO(data), ndmin=2)
        if len(expected) < 100:
            parser.error('Clip too short')
        print('Capturing a silent dancer window in', folder, flush=True)
        subprocess.run([args.app.resolve(), '--paint-qa', pack, pcm, folder, style],
                       timeout=120, check=True)
    (folder/'reference.txt').write_bytes(data)
    report = inspect(folder, expected)
    print({k:v for k,v in report.items() if k != 'events'})
    print(folder/'review.html')


if __name__ == '__main__':
    main()
