"""Pair a reference crop with real paint events on the same silent timeline."""
import argparse
import csv
from bisect import bisect_right
from pathlib import Path
import subprocess
import tempfile


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('video', type=Path)
    cli.add_argument('frames', type=Path)
    cli.add_argument('--origin', type=float, required=True, help='paint capture start in video seconds')
    cli.add_argument('--start', type=float, required=True)
    cli.add_argument('--seconds', type=float, required=True)
    cli.add_argument('--crop', type=int, nargs=3, required=True, metavar=('SIDE','X','Y'))
    args = cli.parse_args()
    with (args.frames/'paint.csv').open() as f:
        times = [int(row['end_ns'])*1e-9 for row in csv.DictReader(f)]
    offset = args.start-args.origin
    if not times or offset < times[0] or args.seconds <= 0 or offset+args.seconds > times[-1]:
        cli.error('Selected interval must lie within the paint capture')
    side,x,y = args.crop
    dest = args.frames/'comparison.mp4'
    # Display each completed paint until the next one. Never interpolate poses.
    with tempfile.TemporaryDirectory() as tmp:
        for i in range(round(args.seconds*50)):
            j = bisect_right(times, offset+i/50)-1
            (Path(tmp)/f'{i}.png').symlink_to((args.frames/f'{j}.png').resolve())
        filters = (f'[0:v]crop={side}:{side}:{x}:{y},scale=512:512,fps=50,pad=1024:512:0:0:0x232323[bg];'
                   '[1:v]scale=512:-2[fg];[bg][fg]overlay=512:(H-h)/2:shortest=1')
        subprocess.run(['ffmpeg','-v','error','-y','-ss',str(args.start),'-i',args.video,
                        '-framerate','50','-i',str(Path(tmp)/'%d.png'),'-filter_complex',filters,
                        '-an','-c:v','libx264','-pix_fmt','yuv420p',dest],check=True)
    print(dest)


if __name__ == '__main__':
    main()
