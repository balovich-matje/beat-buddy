"""Silent comparison of notebook reactions on local speech and music."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from music_test import build


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--speech", nargs="+", type=Path, required=True)
    parser.add_argument("--music", nargs="+", type=Path, required=True)
    args = parser.parse_args()
    exe = build()
    failures = 0
    with tempfile.TemporaryDirectory() as tmp:
        pcm = Path(tmp)/"input.raw"
        for positive, files in [(True, args.speech), (False, args.music)]:
            for path in files:
                subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-i", path,
                                "-vn", "-ac", "1", "-ar", "48000", "-f", "f32le", pcm],
                               check=True)
                result = subprocess.check_output([exe, "--speech", pcm],
                                                 env=dict(os.environ, QT_QPA_PLATFORM="offscreen"))
                duration, speech, writing = map(float, result.split())
                ok = (writing > 0) == positive
                failures += int(not ok)
                print("PASS" if ok else "REVIEW", path.name, f"{duration:g}s",
                      f"speech {speech:g}s, notebook {writing:g}s")
    raise SystemExit(int(failures > 0))


if __name__ == "__main__":
    main()
