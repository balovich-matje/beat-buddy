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

## Motion review

Install Pillow alongside the existing replay dependencies. Use a trusted unpacked character directory whose first skin has 207, 219, 227 or 243 poses. Any size above 207 enables the extended Shuffle and a full 32-beat review loop when enough audio is available. Run from the project root.

```sh
python3 tools/motion_test.py Characters/PACK
python3 tools/motion_test.py Characters/PACK --track "test-tracks/example.mp3" --styles Shuffle Jumpstyle --out .build/track-motion
python3 -m unittest tools.test_music_test tools.test_motion_test
```

The default runs all styles on 144 beats at 95, 132, 175 and 195 BPM. Beats 8–135 are strong, with a drop on 32–127. The track option instead replays mono audio silently through the native live meter at half gain. Supply an optional pack-specific facing map with `--facing path.json`, e.g. `{"31":-90,"35":0,"56":180}`. Use zero-based runtime IDs, front zero, left negative, back 180. Mirroring is automatic. Unknown pairs are excluded from turns. Check the annotated transition count before comparing.

Open `.build/motion/review.html` beside atlas.png for looping examples and frame stepping. Keep these files private. The native trace columns are milliseconds, pose, mirror, slide, lift, style beat, input beat, active, motion. The viewer samples that 16 ms trace at simulated 30 and 60 Hz. It omits idle variations, effects and OS presentation delays. Skipped counts refer to pose runs lost during resampling. They cannot diagnose GPU frame drops.

Read report.json for events and summary.json for counts. Save a copy of the summary and supply it via `--baseline` on the next run with identical inputs to print changes. Use separate output directories for unrelated runs.

* Units are pixels per 100 pixels of standing height. Head and hip positions estimate silhouette bands. Hair, raised hands and crouches affect these estimates. Review shifts above 12 and 8 pixels respectively, height changes above 12, turns of at least 90 degrees and one-frame poses.
* Contact travel flags over two pixels of horizontal movement during a held drawing within 1.5 pixels of standing ground. Intentional glides qualify too. The tool cannot yet distinguish the weight-bearing foot across drawings.
* Grid Headbanging and Metal check one downstroke per strong beat. Full counts include intensity boundaries. Interior beats 9–135 fail the command on missing or extra hits or median absolute error above 50 ms. Inspect boundary misses separately. Use independently labelled music checks for timing on real songs.

### Beat alignment on a real track

With `--track`, motion review also reads the song's existing timed `head` and `metal` labels in .private/music/labels.json. Duplicate grids are counted once. The `beats` list in report.json separates input beat crossings, the dance's own beat crossings and, for Dab, Headbanging and Metal, visible side changes or downstrokes. Each is scored against the same independent reference at both sample rates. Summary fields include the window start in seconds. A correct detector with missing impacts can indicate deliberate restraint or an animation issue. Inspect the passage before changing choreography. Use steady passages with clear accents and leave room at either end for slightly early and late hits.

For a 219-, 227- or 243-frame Shuffle run, pass `--toes path.json` with measured support-toe X offsets from the unmirrored 512 px canvas centre, keyed by runtime pose number (207–210 and 216–218). Measure the toe touching the floor on the raised-heel foot. The tool applies the pack scale, flip and slide. It flags more than two pixels of spread between the mid-hold contact samples per stride at 100 px standing height. Partial or unannotated strides are excluded. Travel reversal marks a step against the intended horizontal direction within an eight-beat phrase. These checks supplement the within-pose contact estimate.

## Measure overlay paints

Run the preview build in a graphical desktop session. Substitute a local character folder and track.

```sh
python3 tools/paint_test.py Characters/PACK "test-tracks/example.mp3" --style Shuffle --start 30 --seconds 12
python3 -m unittest tools.test_paint_test
```

Use --app with the native executable path for other build layouts. Choose 2–30 seconds. The test starts cold at the requested offset, feeds decoded audio silently in real time and shows a temporary click-through dancer with isolated settings. It records only the dancer's Qt drawing surface. The extra image copy adds some cost. Captures are limited to 384 MiB.

Open the printed review.html under .build/paint to step through the PNGs. The same folder contains paint.csv, reference.txt and report.json. Times start at the beginning of the test segment. First active time includes audio detection and the first active paint. Active gaps flag paint intervals over 24 ms. Compare individual pose disagreements against unmatched runs, which indicate a whole reference pose was absent from the corresponding window. The reference uses the same audio on an ideal 16 ms timer. Neither measurement includes compositor delays or physical display timing.

### Jumpstyle transition checks

The 175–219 frame Jumpstyle routine uses 32 beats and mirrors the next cycle. The native smoke test checks the 40-pose vocabulary and the maximum 45-degree turn between adjacent keys at every intensity, including changes on half beats. Live replay and the overlay latch intensity for each half beat so a new accent cannot interrupt a pair of quarter-beat drawings. This still allows a correction to the beat clock itself.

For a pack-specific check, run the motion test with --styles Jumpstyle and --facing using measured directions. Review turns, skipped drawings and single-frame poses at both frame rates. Use the paint test on suspected interruptions. A large silhouette change during a tuck or a kick can be intentional.


With 227 frames, review two consecutive 32-beat cycles. The second cycle mirrors the first and changes the rear steps. In runtime order 219–226, the reference headings in degrees are -90, -90, -45, 0, 0, -45, -135 and 180. Check the number of distinct active poses across a sustained dance segment, allowing for four optional pickups below 165 BPM and simplified steps in quiet passages.


With 243 frames, poses 227–234 are a pivot with headings 0, -45, -90, -135, 180, 135, 90, 45. Poses 235–242 use 0, 0, 0, 0, -45, -45, 0, 0. A full spin crosses the back once. A double crosses twice. Check a sustained passage and a breakdown, since the decision is made at bar entry. The smoke test checks spin order, cooldown and completion through an intensity change.

The 243-frame Jumpstyle routine uses full leg extensions as short accents in high energy phrases. The smoke test samples all combinations every 10 ms at 95, 135, 175 and 195 BPM and limits consecutive extended poses to 110 ms on a steady clock. This is a pose classification, not a measurement of joint angles. Actual paint intervals can vary. A single turn takes one beat through 160 BPM and 1.5 beats above it. Double turns take two beats and are restricted to the lower tempo range. At 30 fps, an individual spin angle can appear for a single frame. Check for skipped angles and unintended reversals.

## Reference motion and artwork checks

On macOS with Swift, Apple Vision, ffmpeg, NumPy and Pillow, choose one continuous shot and a square crop around one full dancer. Start at an observed landing. Supply the measured BPM and native frame rate. This tool does not infer the tempo or compensate for a moving camera.

```sh
python3 tools/pose_test.py "dance-references/example.mp4" --start 38.44 --seconds 4.8 --crop 960,544,48 --fps 50 --bpm 150 --beats 4 --keys 8 --out .build/poses/four
python3 tools/pose_art.py .build/poses/four/report.json path/to/poses/*.png
python3 -m unittest tools.test_pose_test
```

The crop is size,x,y in source pixels. Use short windows. The offline review.html embeds the cropped video frames without sound. Keep the entire output directory private. raw.json contains detector candidates. report.json contains per-frame points in normalized image coordinates, flags, near-floor ankles, projected knee angles (straight = 180 degrees), wrist speeds in body scales per second and key indices per repeat. Joint prefixes l/r are anatomical sides, with s/e/w for shoulder/elbow/wrist and h/k/a for hip/knee/ankle. Confidence below 0.3 is excluded by default. Possible side swaps require visual verification.

Torso and knee summaries are the 5th, 50th and 95th percentiles. Scale is the distance from median nose to estimated floor (95th percentile ankle Y). A near-floor ankle is within 5% of scale of that floor or lower. It does not prove weight bearing. The guide preserves observed segment directions with approximate fixed lengths. Override defaults with --lengths and a JSON object in canvas fractions keyed by neck, nose, s, e, w, h, k, a. Foreshortening, crossed limbs and occlusions need review. Never treat the guide as recovered 3D anatomy.

For similarly framed square RGBA sprites, pose_art.py reports incomplete knees separately from possible deep bends and wide boot spans. Review threshold defaults use the reference lower knee percentile minus 10 degrees, and upper two-ankle span percentile plus 0.12 for boots. Sprite span uses the bottom tenth of the silhouette relative to silhouette height. These are heuristics across different proportions. Compare against approved and rejected art before applying to a new character. Review uncertain frames before accepting a batch.

### Calibrating the guide

Use at least two upright, unforeshortened approved sprites. Save a local JSON object mapping each PNG filename to joint positions in pixels from the top left. Use the keys above plus crown (top of the head). Mark the middle of the pelvis as root, the base of the neck as neck, wrists just before the hands and ankle centres above the boots. Include crown, neck, root and both ankles in every sprite. Each segment needs observations from at least two sprites. Choose a separate holdout set to check proportions.

```sh
python3 tools/calibrate_pose.py Characters/PACK anchors.json --check holdout.json --out .build/profile
python3 tools/pose_test.py clip.mp4 --start 38.44 --seconds 4.8 --bpm 150 --crop 960,544,48 --lengths .build/profile/profile.json --out .build/review
```

The profile uses median projected lengths, normalized by canvas size. calibration.json records per-sprite estimates and signed holdout differences in percent. The guide preserves forearm, upper arm, thigh and shin lengths. Hip and shoulder widths contract in profile views. A single vertical offset registers median near-floor contacts to the profile ankle line without flattening jumps. The head oval is schematic. Contact error is signed in canvas fractions, positive downward. It measures ankle registration, not toe slip. Wrist and ankle changes over 18 projected limb lengths per second are review candidates, not proof of tracking error.

Open review.html and expand Correct a joint. Choose the anatomical joint, click the location on the source, and export corrections. Run the same command with `--edits pose-edits.json` to recompute. The edits file maps zero-based frame indices to normalized crop coordinates, e.g. `{"9":{"ra":[0.65,0.48]}}`. A null coordinate suppresses a detection. Keep the exact same crop, timing and video. Raw detector output remains in raw.json. Keep all profiles, annotations and outputs local.

### Jumpstyle 2.0

The 299-frame layout uses --tricks in the character toolkit for sheets
32–38. It adds leg keys, catches, rear views and airborne moves to
Jumpstyle 2.0. The older 267-frame --hardjump layout retains its basic
routine. Both use the same style index. Regular Jumpstyle
and the regression style list stay independent. Replay both styles
on the same input and compare visible changes at 60 fps. Three
drawings per beat is the approximate target during sustained dancing.
Allow brief faster rotations and quieter two-pose steps.

Run these checks on local data. Replace paths and shoe coordinates for each clip.

```sh
python3 tools/pose_cycles.py "$POSES/report.json" --cycle 2 --samples 24
python3 tools/shoe_test.py "$CROPS" 100 5 --points 388 436 431 431
python3 tools/motion_test.py "$PACK" --styles Dab Jumpstyle2 --facing "$FACING" --track "$VIDEO" --out .build/lab
python3 tools/material_test.py .build/lab/atlas.png --baseline 267 --count 299
python3 tools/paint_test.py "$PACK" "$VIDEO" --style Jumpstyle2 --start 35 --seconds 14
python3 tools/pose_preview.py "$VIDEO" "$PAINT_FRAMES" --origin 35 --start 38.44 --seconds 4.8 --crop 960 544 48
```

Use repeats of the same step and facing. Raw aligned rows record donor indices.
Selected rows use cyclic arm smoothing. Inspect travel at the loop boundary
and every missing joint. The optional OpenCV tracker expects sorted,
zero-padded crops and measures screen drift in pixels, including camera
motion. Stop at occlusions. Material flags use the first baseline poses
of a dark bob and light suit. Occlusion and lighting can trigger review.
The silent comparison uses finished Qt paints at 50 fps. Set origin to
the start used in paint_test. Verify cold starts separately from full tracks.

In report.json, coverage counts active poses and time per annotated angle.
Use a JSON map from frame number to degrees with front at 0 and left
profile at -90. Check unknown samples before interpreting dominant_share
or longest_ms. Unlabelled poses break a run. Mirrored back views count as
the same direction. A tucked airborne pose may flag a height change.
Check the actual landing in the silent preview before changing scale.

### Facing and anatomy review

Run the following on a local pack and footwork traces after installing OpenCV, NumPy and Pillow.

```sh
python3 tools/pose_audit.py "$PACK" "$FACING" .build/track-motion/live-*.txt --out .build/audit
```

Supply trusted angles for several views of the same character in the JSON format used by --facing. The tool compares upper colour and silhouette patches, checks existing labels by excluding each target from its neighbours and estimates missing headings using mirrored anchors. The margin measures separation between two candidates. It is not a probability. Review audit.json, especially turns where the head leads the torso. proposed.json preserves all existing labels and only adds confident suggestions. Manually check additions before reusing the file. Width flags compare the head, torso and calf with the median of at least four same-angle anchors. Tucks and obscured limbs require visual judgement.

The revised glide has six mid-hold contact samples per stride. The replay checker also recognises the previous four-view traces. Compare motion during holds separately from support drift between views.

### Silent endurance replay

Keep private inputs in Media/test-tracks, Media/test-recordings and Media/dance-references. With a Jumpstyle 2 pack and at least one hour of local music, run

```sh
python3 tools/endurance.py "$PACK" Media/test-tracks/*.mp3
```

Supply one local mix instead of the glob to check a particular set. Use --seconds for shorter runs. This needs ffmpeg and NumPy. It streams decoded mono audio to temporary disk storage (about 660 MiB per hour) and replays the same uninterrupted timeline separately for Shuffle and Jumpstyle 2. The JSON at .build/endurance.json reports track boundaries, frame coverage and pose changes. The checks cover timeline continuity and valid sprite indices. Use labelled beats for sync accuracy and real-time display tests for performance.

### Notebook reaction

Use two sets of local audio files. The first should contain extended conversation. The second should include vocals, quiet breakdowns, rhythmic passages and other cases where the notebook should stay hidden.

```sh
python3 tools/speech_test.py --speech Media/speech/*.wav --music Media/test-tracks/*.mp3
```

Each recording starts with fresh state. The replay compares time classified as conversation with time actually showing notebook frames. A positive case passes if the notebook appears at least once. A negative case fails if it appears at all. These checks don't measure word recognition or prove that a passage is speech. The detector only looks at level changes, pauses and how regularly the accents repeat.

### Full artwork and performance checks

Run `python3 tools/art_audit.py "$PACK"` to scan a single toolkit skin, including unused footwork and notebook frames. The report in `.build/art-audit.json` flags clipping, disconnected pixels, possible pale edges, unexpected foot lines and exact footwork duplicates. Compare head width and height within upright glide or notebook groups. Pale suit edges and jumps may be intentional. Use pose_audit.py for facing checks and palette_test.py for dark-brown hair.

With ffmpeg and Python psutil, run `python3 tools/benchmark.py "$EXE" "$PACK" "$TRACK" --start 30 --seconds 12`. This opens temporary click-through dancers and uses a silent replay with isolated settings. Compare Auto with `--budget 1` (power saving) or `--budget 2` (full speed). CPU is the median sampled percent of one core after warm-up. Tick rate measures timer updates, not compositor frames. The GPU reading is for the whole Mac. Linux battery readings require a discharging battery that reports power_now. Missing measurements are null. Compare runs on the same screen with similar background load.
