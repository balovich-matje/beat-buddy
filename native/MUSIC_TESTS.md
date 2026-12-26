# Silent music regression tests

From the project root, install the normal native build dependencies, Python 3.9+, NumPy and FFmpeg on PATH. Put local MP3, WAV, FLAC, M4A, OGG or AAC files supported by Qt in `test-tracks/`. Run before and after changes to rhythm or choreography.

```sh
python3 -m unittest tools.test_music_test
python3 tools/music_test.py
```

Read `.build/music/report.md` for changes and annotated sections. The full measurements are in `.build/music/run.json`. Neither audio nor art is required for the metric unit tests. Keep tracks, reports and annotations local.

Each song runs through the native file analyzer and a simulation of live input feeding mono 48 kHz PCM to the native meter. Live passes cover fixed 5%, 20%, 50% and 100% amplitude, changing gain every eight seconds, starting halfway through and hard cuts after the previous song's final 12 seconds in filename order. The first song has no preceding track. The simulation uses 768, 1024 or 1536 samples per callback depending on scenario. It samples all eleven routines on a fixed 16 ms clock with the full 207-frame capabilities. Inactive frames count as one idle pose. OS capture latency, device gain, rendering and artwork still need visual playback checks.

## Baseline

Review the first run and explicitly save a comparison point. This records existing issues too. Reruns never overwrite this file.

```sh
mkdir -p .private/music
cp .build/music/run.json .private/music/baseline.json
python3 tools/music_test.py --strict
```

Only repeat the copy when accepting a new comparison point. Strict mode returns a failure on baseline differences or checks needing review. Normal runs still fail on build, decoding and trace errors. A new track or changed predecessor starts a new comparison. Unlabelled songs have measurements only.

Each ten-second window stores median BPM, BPM range and one array per style in STYLES order. Arrays contain unique pose IDs, changes including mirrors, internal flashes shorter than 64 ms, longest hold in ms and longest repeated phrase in ms (2–12 pose changes repeated at least three times). Holds and loops are clipped at window edges. Repetition can be intentional. The report flags shifts over 2 BPM median or 5 BPM range, or differences of at least 3 poses, 5 changes, 2 flashes, 500 ms hold or 1500 ms loop.

## Reference sections

Optional `.private/music/labels.json` maps each file's SHA-256 from run.json to an array of targets. Example for a steady passage with a kick 100 ms after track start or an integer number of beats later

```json
{
  "replace-with-sha256": [
    {"kind":"head", "from":16, "to":32, "bpm":120, "phase_ms":100},
    {"kind":"wave", "from":32, "to":40, "bpm":120}
  ]
}
```

Use seconds from song start, end exclusive. Choose a beat anchor independently by listening or measuring transients. Split tempo changes into separate passages. Sections outside a partial replay are uncovered. All targets expect at least 85% of samples within 3 BPM.

* `tempo` checks tempo alone when a passage has no unambiguous kick anchor.
* `head` and `metal` match downstroke onsets to the nearest beat within 45% of a period, one to one. Review if combined extras and misses exceed 10% (minimum allowance two), median absolute error exceeds 85 ms or signed timing shifts by over 85 ms between first and last four matches. A shift can reflect acquisition or recovery. Check the recording before changing the engine.
* `quiet` allows at most one strong downstroke.
* `entrance` expects Dash Wave activity within 1.5 seconds. Use `wave`, `hips` or `arms` for at least 80% of a section in that motif. On hips or arms labels set `needs_start_s` to the time of the earlier phrase required for exact matching. If playback starts later the test checks for active movement and reports the change of target.

Keep reference sections stable across comparisons. Treat thresholds as review prompts. Watch a sample of both changed and unchanged passages before deciding what looks good.
