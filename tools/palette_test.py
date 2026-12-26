"""Compare short brown hair across one unpacked skin using the native renderer."""
import argparse
import json
import os
from pathlib import Path
import subprocess

if __package__:
    from .music_test import build
else:
    from music_test import build


def compare(rows, reference=6, tolerance=8):
    if not 0 <= reference < len(rows) or tolerance < 0:
        raise ValueError('Invalid reference or tolerance')
    report = {}
    for name, offset in [('source', 0), ('dark-brown', 4)]:
        samples = [row[offset:offset+4] for row in rows]
        count, *target = samples[reference]
        if not count:
            raise ValueError('Too few brown pixels in reference pose')
        frames = []
        for index, (pixels, *rgb) in enumerate(samples):
            delta = max(abs(x-y) for x, y in zip(target, rgb)) if pixels else None
            frames.append(dict(frame=index, pixels=pixels, rgb=rgb, delta=delta,
                               review=delta is None or delta > tolerance))
        medians = sorted(f['delta'] for f in frames if f['delta'] is not None)
        report[name] = dict(reference=reference, rgb=target, tolerance=tolerance,
                            maximum=medians[-1], frames=frames,
                            flagged=[f['frame'] for f in frames if f['review']])
    return report


def audit(exe, folder, out, reference=6, tolerance=8):
    result = subprocess.check_output([exe, '--palette', folder], text=True,
                                     env=dict(os.environ, QT_QPA_PLATFORM='offscreen'))
    rows = [list(map(int, line.split())) for line in result.splitlines()]
    report = compare(rows, reference, tolerance)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(report, indent=2))
    for name, data in report.items():
        print(name, len(data['flagged']), 'of', len(rows), 'need review, max channel difference', data['maximum'])
    print(out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pack', type=Path)
    parser.add_argument('--reference', type=int, default=6)
    parser.add_argument('--tolerance', type=int, default=8)
    parser.add_argument('--out', type=Path, default=Path('.build/palette.json'))
    args = parser.parse_args()
    audit(build(), args.pack, args.out, args.reference, args.tolerance)
