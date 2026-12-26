"""Silent native dance replay. See native/MUSIC_TESTS.md for scenario and label formats."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / ".build/music"
PRIVATE = ROOT / ".private/music"
STYLES = ["Freestyle", "Shuffle", "Jumpstyle", "Groove", "Dab", "Tecktonik",
          "Industrial", "Headbanging", "Caramelldansen", "Dash Wave", "Metal"]
RATE = 48000
VERSION = 1


def build():
    cmd = ["cmake", "-S", ROOT, "-B", OUT, "-DCMAKE_BUILD_TYPE=Release"]
    if sys.platform == "darwin" and shutil.which("brew"):
        prefix = subprocess.check_output(["brew", "--prefix"], text=True).strip()
        cmd += ["-DCMAKE_PREFIX_PATH=" + prefix,
                "-DQt6Multimedia_DIR=" + prefix + "/opt/qtmultimedia/lib/cmake/Qt6Multimedia"]
    subprocess.run(cmd, check=True)
    subprocess.run(["cmake", "--build", OUT, "--target", "BeatBuddyReplay", "--config", "Release"], check=True)
    for sub in ["", "Release"]:
        exe = OUT / sub / ("BeatBuddyReplay.exe" if os.name == "nt" else "BeatBuddyReplay")
        if exe.is_file():
            return exe
    raise FileNotFoundError("BeatBuddyReplay executable missing")


def trace(exe, *args):
    data = subprocess.check_output([exe, *map(str, args)], timeout=240,
                                   env=dict(os.environ, QT_QPA_PLATFORM="offscreen"))
    a = np.loadtxt(io.BytesIO(data), ndmin=2)
    if len(a) < 2 or a.shape[1] != 9 + len(STYLES) or not np.isfinite(a).all() or np.any(np.diff(a[:, 0]) <= 0):
        raise ValueError("Invalid or empty native trace")
    return a


def scenarios(exe, track, folder, previous):
    yield "file", trace(exe, track)
    pcm = folder / "track.f32"
    subprocess.run(["ffmpeg", "-nostdin", "-loglevel", "error", "-y", "-i", track,
                    "-ac", "1", "-ar", str(RATE), "-f", "f32le", pcm], check=True)
    for gain in (5, 20, 50, 100):
        yield f"live-{gain}", trace(exe, pcm, 0, 768, gain / 100)
    yield "gain-switch", trace(exe, pcm, 0, 1536, 0)
    mid = int(pcm.stat().st_size / (4 * RATE) * 500)
    yield "cold-mid", trace(exe, pcm, mid, 1024, .5)
    # Carry meters and animation clocks across a hard cut between songs.
    if previous:
        joined = folder / "joined.f32"
        with joined.open("wb") as f, pcm.open("rb") as src:
            f.write(previous)
            shutil.copyfileobj(src, f)
        yield "track-change", trace(exe, joined, -len(previous) // 192, 768, .5)


def poses(x):
    cuts = np.r_[0, np.flatnonzero(np.diff(x)) + 1, len(x)]
    durations = np.diff(cuts) * 16
    # Consecutive repeats of a short phrase, ignoring pose hold times.
    seq = x[cuts[:-1]]
    loop = 0
    for lag in range(2, min(12, len(seq) // 3) + 1):
        start = 0
        for i in range(lag, len(seq)):
            if seq[i] != seq[i-lag]:
                start = i-lag+1
            elif i-start+1 >= 3*lag:
                loop = max(loop, cuts[i+1] - cuts[start])
    return [len(np.unique(np.abs(x))), len(cuts) - 2, int(sum(durations[1:-1] < 64)),
            int(max(durations)), int(loop * 16)]


def windows(a):
    result = {}
    for w in np.split(a, np.where(np.diff(a[:, 0] // 10000))[0] + 1):
        bpm = w[:, 1]
        result[str(int(w[0, 0] // 10000) * 10)] = [
            round(float(np.median(bpm)), 1), round(float(np.ptp(bpm)), 1),
            *[poses(w[:, i]) for i in range(9, 9 + len(STYLES))]]
    return result


def compare(old, new):
    changes = []
    for start in sorted(set(old) | set(new), key=int):
        if start not in old or start not in new:
            changes.append([start, "coverage", "window changed"])
            continue
        a, b = old[start], new[start]
        if abs(a[0]-b[0]) > 2 or abs(a[1]-b[1]) > 5:
            changes.append([start, "tempo", f"median/range {a[:2]} → {b[:2]}"])
        for name, x, y in zip(STYLES, a[2:], b[2:]):
            if (abs(x[0]-y[0]) >= 3 or abs(x[1]-y[1]) >= 5 or
                    abs(x[2]-y[2]) >= 2 or abs(x[3]-y[3]) >= 500 or abs(x[4]-y[4]) >= 1500):
                changes.append([start, name, f"poses/changes/short/hold/loop {x} → {y}"])
    return changes


def timing(hits, grid, period):
    # Match each downstroke to at most one annotated beat and vice versa.
    residuals = {}
    for t in hits:
        i = round((t - grid[0]) / period)
        if 0 <= i < len(grid):
            err = t - grid[i]
            if abs(err) <= period * .45 and abs(err) < abs(residuals.get(i, period)):
                residuals[i] = err
    error = np.array([residuals[i] for i in sorted(residuals)])
    return dict(missed=len(grid)-len(error), extra=len(hits)-len(error),
                median_ms=round(float(np.median(abs(error)))) if len(error) else None,
                drift_ms=round(float(np.median(error[-4:])-np.median(error[:4]))) if len(error) >= 8 else None)


def assess(a, label):
    lo, hi, kind = label["from"] * 1000, label["to"] * 1000, label["kind"]
    if a[0, 0] > lo or a[-1, 0] < hi - 32:
        return {"status": "uncovered"}
    w = a[(a[:, 0] >= lo) & (a[:, 0] < hi)]
    if not len(w):
        raise ValueError("Empty annotation window")
    down = abs(a[:, 19]) == 199 if kind == "metal" else np.isin(abs(a[:, 16]), [143, 147])
    hits = a[np.flatnonzero(np.diff(down.astype(int)) == 1)+1, 0]
    hits = hits[(hits >= lo) & (hits < hi)]
    bpm = label["bpm"]
    measured = w[:, 5 if kind in ("head", "metal", "quiet") else 1]
    result = dict(bpm=round(float(np.median(measured)), 2),
                  within_3bpm=round(float(np.mean(abs(measured-bpm) <= 3)), 3))
    good = result["within_3bpm"] >= .85
    if kind == "tempo":
        pass
    elif kind in ("head", "metal"):
        period = 60000 / bpm
        offset = label["phase_ms"]
        grid = np.arange(offset + np.ceil((lo-offset)/period)*period, hi, period)
        result.update(timing(hits, grid, period))
        good &= (result["missed"] + result["extra"] <= max(2, len(grid)*.1)
                 and result["median_ms"] is not None and result["median_ms"] <= 85
                 and abs(result["drift_ms"] or 0) <= 85)
    elif kind == "quiet":
        result["whips"] = len(hits)
        good &= len(hits) <= 1
    elif kind in ("wave", "hips", "arms"):
        mask = {"wave": w[:, 8] == -1, "hips": w[:, 8] == 0, "arms": w[:, 8] > 0}[kind]
        # A mid-song listener did not hear the earlier sections. Check
        # active motion instead of assuming a particular section number.
        if kind in ("hips", "arms") and a[0, 0] > label.get("needs_start_s", float("inf")) * 1000:
            mask = w[:, 8] >= 0
            result["target"] = "any active motif"
        result["fraction"] = round(float(np.mean(mask)), 3)
        good &= result["fraction"] >= .8
    elif kind == "entrance":
        indices = np.flatnonzero(w[:, 8] >= 0)
        result["delay_ms"] = int(w[indices[0], 0]-lo) if len(indices) else None
        good &= len(indices) > 0 and result["delay_ms"] <= 1500
    else:
        raise ValueError(kind)
    result["status"] = "pass" if good else "review"
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--strict", action="store_true")
    args = parser.parse_args()
    tracks = sorted(p for p in (ROOT / "test-tracks").iterdir()
                    if p.suffix.lower() in {".mp3", ".wav", ".flac", ".m4a", ".ogg", ".aac"} and not p.name.startswith("."))
    if not tracks:
        sys.exit("Add audio to test-tracks first")
    exe = build()
    PRIVATE.mkdir(parents=True, exist_ok=True)
    labels = PRIVATE / "labels.json"
    refs = json.loads(labels.read_text()) if labels.exists() else {}
    run = {"version": VERSION, "tracks": {}}
    previous = None
    prior = None
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        for path in tracks:
            key = hashlib.sha256(path.read_bytes()).hexdigest()
            print(path.name, flush=True)
            tests = {}
            run["tracks"][key] = dict(name=path.name, scenarios=tests, previous=prior)
            for name, a in scenarios(exe, path, folder, previous):
                tests[name] = dict(windows=windows(a), checks=[
                    dict(label=l, **assess(a, l)) for l in refs.get(key, [])])
            with (folder / "track.f32").open("rb") as f:
                size = f.seek(0, 2)
                f.seek(max(0, size - RATE * 4 * 12))
                previous = f.read()
            prior = key
    (OUT / "run.json").write_text(json.dumps(run), encoding="utf8")
    return report(run, args.strict)


def report(run, strict):
    baseline = PRIVATE / "baseline.json"
    old = json.loads(baseline.read_text()) if baseline.exists() else dict(version=VERSION, tracks={})
    if old["version"] != VERSION:
        sys.exit("Incompatible baseline format")
    changes, checks, rows = [], [], []
    for key, track in old["tracks"].items():
        if key not in run["tracks"]:
            changes.append(f'{track["name"]} missing or replaced')
    for key, track in run["tracks"].items():
        before = old["tracks"].get(key, {})
        title = track["name"]
        rows += [f"## {title}", "", "Scenario | Seconds | Target | Result | Metrics",
                 "---|---|---|---|---"]
        prior = before.get("scenarios", {})
        for name in prior.keys() - track["scenarios"].keys():
            changes.append(f"{title} · {name} removed")
        for name, data in track["scenarios"].items():
            prefix = f"{title} · {name}"
            if name not in prior or (name == "track-change" and before["previous"] != track["previous"]):
                changes.append(prefix + " · no comparable run")
            else:
                for t, style, delta in compare(prior[name]["windows"], data["windows"]):
                    changes.append(f"{prefix} · {t}s · {style} · {delta}")
                for a, b in zip(prior[name]["checks"], data["checks"]):
                    if a["label"] == b["label"] and (a["status"] != b["status"] or
                            abs((a.get("median_ms") or 0)-(b.get("median_ms") or 0)) >= 25):
                        changes.append(f'{prefix} · {b["label"]["from"]}s · {a} → {b}')
            if not data["checks"]:
                rows.append(f'{name} | full run | — | measured only | {len(data["windows"])} windows')
            for item in data["checks"]:
                l = item["label"]
                checks.append(item["status"])
                metrics = " ".join(f"{k}={v}" for k, v in item.items() if k not in ("label", "status"))
                rows.append(f'{name} | {l["from"]}–{l["to"]} | {l["kind"]} | {item["status"]} | {metrics}')
        rows.append("")
    total = sum(len(t["scenarios"]) for t in run["tracks"].values())
    summary = (f'{len(run["tracks"])} songs, {total} scenarios, {len(STYLES)} styles. '
               f'{checks.count("pass")} checks passed, {checks.count("review")} need review, '
               f'{checks.count("uncovered")} outside playback. {len(changes)} baseline differences.')
    report_path = OUT / "report.md"
    report_path.write_text("\n".join(["# Music replay", "", summary, "", "## Baseline differences", "",
                                     *["- " + x for x in changes], "", *rows]), encoding="utf8")
    print(summary, report_path)
    return int(strict and bool(changes or "review" in checks))


if __name__ == "__main__":
    sys.exit(main())
