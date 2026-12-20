# Character contributions

Open this repository in your coding agent and say **Add character X. Follow AGENTS.md.**

Use a separate folder per character. Example (Windows: use `py -3` instead of `python3`):

1. `python3 tools/character.py prepare nova "Nova"` prints two exact prompts and creates `.build/art/nova/`. Replace Nova with the requested name and add a consistent outfit description to both prompts.
2. If a native image tool is available, use it. Otherwise open ChatGPT in a browser. Paste `1.txt` with the design reference. Download the original transparent PNG (not a screenshot) as `.build/art/nova/1.png`. In the same chat attach it as a style reference, paste `2.txt` and save as `.build/art/nova/2.png`. Then tell the agent **Sheets ready, continue**.
3. Install Pillow in your project environment (`python3 -m pip install Pillow`). Run `python3 tools/character.py build nova "Nova"`. If a cell touches an edge, correct the sheet, not the character's proportions. Use equal resolution for both sheets. The last spare cell is ignored.
4. Inspect `.build/art/nova/black.png` and `white.png` at full size. Repair any clipping, wrong limbs, drifting feet or inconsistent poses. Run `python3 tools/character.py check nova "Nova"`. Clean-build the native target with -DBEATBUDDY_BUNDLE_ART=ON and select the new character. Check shuffle, freestyle, jump, dab both ways, idle and music pauses.
5. Document provenance and permission in `Characters/nova/SOURCE.md`. Keep the pack and provenance local. See ASSETS.md.

For new dance sheets, start with a comfortable upright stance and relaxed knees. Reserve wide squats for moves that specifically call for them. In Industrial, alternate planted guards with heel lifts, weight shifts and torso twists. Use brief lunges for accents and return to a narrow stance on recovery.
