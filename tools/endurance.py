"""Continuous silent replay across local files, using the live detector."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from music_test import build


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('pack', type=Path)
    cli.add_argument('tracks', type=Path, nargs='+')
    cli.add_argument('--seconds', type=int, default=3600)
    cli.add_argument('--out', type=Path, default=Path('.build/endurance.json'))
    args = cli.parse_args()
    if args.seconds < 1 or any(not p.is_file() for p in args.tracks):
        cli.error('Specify local files and a positive duration')
    skin = json.loads((args.pack/'pack.json').read_text())['skins'][0]
    count = len(skin['footwork']) + 31
    if count not in (267,299):
        cli.error('Select a pack with Jumpstyle 2 support')
    exe = build()
    with tempfile.TemporaryDirectory() as tmp:
        raw = Path(tmp)/'audio.raw'
        rate = 48000*4
        starts = []
        with raw.open('wb') as f:
            for path in args.tracks:
                left = args.seconds-f.tell()/rate
                if left <= 0:
                    break
                starts.append(round(args.seconds-left,3))
                subprocess.run(['ffmpeg','-nostdin','-v','error','-i',path,'-t',str(left),
                                '-vn','-ac','1','-ar','48000','-f','f32le','-'],stdout=f,check=True)
            duration = f.tell()/rate
        if duration < args.seconds-.02:
            cli.error(f'Only {duration:.2f} seconds of audio available')
        result = dict(seconds=duration, track_starts=starts)
        for style,index in [('Shuffle',1),('Jumpstyle2',11)]:
            trace = Path(tmp)/'trace'
            with trace.open('wb') as f:
                subprocess.run([exe,'--motion',str(index),raw,'0','768','0.5'],stdout=f,check=True,
                               env=dict(os.environ,QT_QPA_PLATFORM='offscreen',BEATBUDDY_FRAMES=str(count)))
            a = np.loadtxt(trace,ndmin=2)
            if (a.shape[1]!=9 or not np.isfinite(a).all() or np.any(np.diff(a[:,0])!=16)
                    or abs(a[-1,0]-duration*1000)>17 or np.any((a[:,1]<0)|(a[:,1]>=count))):
                raise ValueError('Invalid frames or incomplete timeline')
            active = a[:,7]>0
            changes = np.any(np.diff(a[:,1:3],axis=0)!=0,axis=1)
            result[style] = dict(samples=len(a), active_seconds=round(float(active.sum())*.016,2),
                                 drawings=len(np.unique(a[active,1])),
                                 changes=int(sum(changes & active[1:] & active[:-1])))
        args.out.parent.mkdir(parents=True,exist_ok=True)
        args.out.write_text(json.dumps(result,indent=2))
        print(result)


if __name__=='__main__':
    main()
