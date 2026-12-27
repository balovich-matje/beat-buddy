# Create a character with up to eleven dances

Use `--spins` for prepare, build, check and export for the latest 243-frame pack. This includes the previous extensions. Sheet 30 is a full turn in eight 45-degree views, starting front and turning toward screen left. Hold one balance pose throughout. Keep the same boot planted and clear of the free heel. Sheet 31 adds eight Jumpstyle accents. Compare leg silhouettes at desktop size, especially crossings and grabs. Older apps need a shorter pack.

Use `--wheels` for prepare, build, check and export for the full 227-frame set. This includes the glide sheets below. Sheet 29 adds Jumpstyle rear grabs, back kicks, a knee lift, side kicks and a crossed landing as step188.png through step195.png. Keep the upper silhouette centered, with a consistent standing height. The new archive requires an app that supports 227 frames. Existing shorter packs retain their previous Jumpstyle sequence.

Use `--glide` for prepare, build, check and export to include the 219-frame Shuffle extension. Sheet 27 uses four profile glide poses across the top. Sheet 28 uses four diagonal pivots and four side-view weight transfers. Use the same head height and leg widths as the existing Shuffle poses. Check the toe contact points against the reference at desktop size. Older clients need a compatible shorter archive.

The glide build scales each sheet uniformly against its upright poses. Check and export print a review warning for standing-height differences above 2.5% and profile upper-silhouette width relative to height differing by more than 6% from sheet 27. Compare the previews before accepting a warning. Hair and hats can change silhouette width, and the check does not measure individual bones.

For Metal use `--metal` for prepare, build, check and export. Sheet 26 adds eight planted horns poses after Dash Wave. The resulting 207-frame archive requires a Metal-capable app build. Use `--dash` for compatibility with v0.13.0.

For all ten dances in v0.11.0, append `--dash` to prepare, build, check and export. Follow the same steps with 25 sheets and 199 frames. The instructions below default to the nine-dance format for compatibility.

Open the latest repository in a coding agent and ask it to **create Nova following AGENTS.md and Characters/README.md**. Include a design description or artwork you can use. An existing character pack is optional. The toolkit prepares prompts, processes art and exports a portable file. An image generator or artist supplies the drawings.

Use Python 3.9+ and Pillow 9.1+ in a project environment. On Windows replace `python3` with `py -3`. Run from the repository root. Choose a new lowercase slug and display name for each character.

## 1. Prepare

```sh
python3 -m pip install "Pillow>=9.1"
python3 tools/character.py prepare nova "Nova" --design "Copper bob, teal flight suit, white high-tops"
```

Find 20 numbered prompts and an ordered `frames.json` in `.build/art/nova/`. Rerunning prepare refreshes prompts and preserves existing PNGs. For an optional local motion guide run

```sh
python3 tools/character.py extract nova "/path/to/reference.bbpack"
```

This writes individual PNGs and matching numbered sheets to a separate `reference/` subfolder. Older packs only supply their available groups. Keep reference art private and use it for motion and scale. Draw each new pose for the new character. Extraction refuses to overwrite a previous reference.

## 2. Draw the sheets

Approve the first sheet for appearance. Reuse it as the identity reference on every subsequent sheet, adding the corresponding motion guide if appropriate. Keep face, palette, outline, head size, lighting and costume consistent. Use comfortable upright legs with relaxed knees. Reserve wide squats for deliberate accents. In Industrial alternate planted guards with heel lifts, twists, brief lunges and recovery.

If the agent lacks image generation, use each numbered prompt in an image chat and download the original transparent PNG. Save `1.png` through `20.png` next to the prompts. Resume from missing numbers. Use 2048×1024 transparent sheets with four columns and two rows of equal square cells. Read left to right, top row first. Sheet 4 cell 8 is spare. Regenerate any opaque, clipped or inconsistent sheet. Never key out a background or stretch a pose.

| Sheets | Drawings | Purpose |
|---|---:|---|
| 1–4 | 31 | Base movement, idle, gestures and fallback Dab |
| 5–8 | 32 | Freestyle, Groove, running man, turns and kicks |
| 9–10 | 16 | Jumpstyle crosses, taps, scissors and pivots |
| 11–12 | 16 | Shuffle glides, salutes, curls and arm sweeps |
| 13 | 8 | Independent left and right Dab hits, hair follow-through, dips and releases |
| 14 | 8 | Tecktonik arm paths and angular accent |
| 15–18 | 32 | Industrial planted phrases, weight transfers, headbangs and turns |
| 19 | 8 | Headbanging whips, horns and nods |
| 20 | 8 | Caramelldansen hip sways and hand flaps |

## 3. Build, review and share

```sh
python3 tools/character.py build nova "Nova"
python3 tools/character.py check nova "Nova"
python3 tools/character.py export nova "Nova"
```

For chunky pixel art, add `--pixel-art` to the build command to preserve hard edges during resizing. The default uses smooth scaling for illustrated sprites.

Build creates `Characters/nova/pack.json` and 159 transparent sprites. It refuses to overwrite an existing directory. Review `black.png` and `white.png` in the prompt directory for halos, clipping, duplicate limbs, inconsistent scale and unstable feet. Back up and move the output folder before rebuilding corrected sheets. Use `check --legacy` only for old 31-frame toolkit folders.

Export validates all slots and writes `.build/art/nova/nova.bbpack`, replacing any previous export there. **Use BeatBuddy 0.10.0 or later for 159 frames.** For the 0.9.0 release use sheets 1–18 and append `--v09` to build, check and export with a separate slug. This creates a 143-frame pack without the final two dances. Test with `BeatBuddy --check --pack /absolute/path/to/nova.bbpack` using a character-free build, or import in the released app with **Characters → Import**. For a [native preview](../native/README.md) clean-build with `-DBEATBUDDY_BUNDLE_ART=ON` and select the local character. Avoid installing the same name twice.

Review Freestyle, Shuffle, Jumpstyle, Groove, Dab, Tecktonik, Industrial, Headbanging and Caramelldansen at quiet, build-up and drop sections. Check fast turns, landings and pauses. Record provenance and permissions in the local character folder. Keep artwork, prompts, reference files and exported packs out of Git. Share only packs you have rights to distribute.

### Optional Jumpstyle turns

For builds supporting 175 frames, add `--turns` to prepare, build, check and export. Sheets 21 and 22 add rear and diagonal combinations. These packs also use a longer Shuffle cycle with one arms-out spin every 128 beats. Extract detects the format automatically. Use the default 159-frame workflow for compatibility with v0.10.0.

### Dash Wave

Use `--dash` on prepare, build, check and export for all ten dances (199 frames). This includes the Jumpstyle extension. Sheets 23–25 add the folded-arm shoulder roll, hip sways and overhead gestures. Draw the boots on a common baseline with no walking. Freestyle can use the shoulder roll during quiet phrases. Older packs keep their own dance lists. The v0.10.0 release cannot load 199-frame packs.

### Optional short brown hair palette

Run `python3 tools/palette_test.py Characters/PACK` to audit a toolkit folder's first skin against idle frame 6. The tool uses the music replay build dependencies. It compares source colours with a simulation of the dark brown material and writes both sets of median RGB values to `.build/palette.json`. Use `--reference 0` for standing or `--tolerance 8` for the default maximum channel difference. Low sample counts require review. Check a few flagged poses and any sculpts with raised hands. This is a colour and position heuristic for a short brown hairstyle. It cannot isolate every hair strand or distinguish all similarly coloured accessories.

To opt in, set `"hairTone": "dark-brown"` on the skin inside pack.json. The renderer darkens warm midtones in the upper silhouette on load. The original PNG files and the toolkit's black and white source previews stay unchanged. Use the motion review for the shaded preview. The check and export commands run the audit automatically for this option. Both the app and CLI include the resulting appearance in BBP1 exports, so imported packs need no material setting.

### Optional Hardjump experiment

Add `--hardjump` to prepare, build, check and export to include both test loops. The 259-frame format appends sheet 32 (diagonal) and sheet 33 (side) as step212.png through step227.png. Keep the boots near the same ground line. Airborne movement is added by the app. The test loops appear only for packs with these sheets. Existing 243-frame characters still count as complete. Clients predating this experiment need an older pack.
