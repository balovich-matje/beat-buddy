# BeatBuddy

A desktop dancer for macOS, Windows and Linux. Private collaboration only. MIT covers code; see ASSETS.md for artwork exclusions.

**Add a character:** open this checkout in your agent and say “Add character X. Follow AGENTS.md and PACKS.md. If you cannot generate images, give me the exact prompts and drop paths.” Use a feature branch and send a pull request. Keep original references and source downloads outside Git.

**macOS:** Build with `sh build.sh`, launch `BeatBuddy.app`, then open ♫ → Options. No artwork or recordings are required to compile. Without a built-in pack, select **Add pack…** and choose a local folder. The app remembers the path; keep that folder accessible. Use original or licensed assets.

## Artists and AI agents

Copy `Template/` to a new folder. Add your own square transparent `stand.png` and edit the skin ID and name in `pack.json`. All 28 moves can initially fall back to this one illustration. Gradually add pose IDs to the frames map in the order specified in the template. See PACKS.md. No provider login or code changes required by the app. Packs are data, never scripts.

## Controls

+ Dancer creates another draggable overlay using the same player, beat clock and loaded images. Open that dancer's Options to choose its skin or remove it; Clear extras removes every secondary window. Audio and most settings are shared. Fixed uses a preset or custom color. Select a dancer in the Characters header to flash its outline. Center returns that dancer to the center of its screen. Visualizer → Gallery previews each style; Bars shows 21 translucent frequency bands from bass to treble with automatic level normalization. Drag to the physical bottom edge, including the Dock region. Color Cycle runs from 120 to 10 seconds per turn. Choose Spark for a beat-reactive electric outline. On silence choose Hide, Rest or Wait. Rest and Wait show occasional Zzz after a delay. Dab alternates direction every two beats through a centered stance. Hover badges distinguish Main from numbered extras; × closes just that extra. Mirror changes only the current dancer. In Gallery, star favorites to sort them first and add skins to the lineup in playback order. Next advances manually; optional cycling advances when another audio file is opened, not on live audio. A live audio pause under 2.6 seconds is held. Open audio… scans a file for drops in advance; live mode cannot see future beats.

## Verification and releases

`sh tests.sh` runs pack tests. `sh check-build.sh` checks the built app. With a compatible pack and a local track, `BeatBuddy.app/Contents/MacOS/Dancer --test track.mp3` checks playback. Use `--render out 64 360 track.mp3` with an existing output directory for native frames at 30 FPS. Update checks require `BeatBuddyRepo` in Info.plist set to `owner/repository` and a numeric CFBundleShortVersionString. The button opens a newer GitHub release, never downloads or installs executables automatically. No repo is configured by default. Windows and Linux x64 file-player previews: see portable/START.txt. To repack, extract the verified Electron 39.2.7 x64 distributions under .build/runtimes/{linux,win32}, place the private atlas including the three Dab sprites in Artwork/Atlas, then run sh portable/package.sh. Click Listen to PC audio for Windows loopback or Linux default monitor capture (requires /usr/bin/parec). No automatic updates. Test with node portable/tests/loopback.cjs and run the executable with --check.