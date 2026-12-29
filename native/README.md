# BeatBuddy native 0.9

Use C++20, CMake and Qt 6.8+ Widgets, Network and Multimedia. `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build --config Release`, `ctest --test-dir build -C Release --output-on-failure`. Set CMAKE_PREFIX_PATH to your Qt installation. On Homebrew use `-DCMAKE_PREFIX_PATH=/opt/homebrew -DQt6Multimedia_DIR=/opt/homebrew/opt/qtmultimedia/lib/cmake/Qt6Multimedia`. Run the resulting BeatBuddy executable (or .app). `--check path/to/song.mp3` adds muted playback. Rebuild after changing packs. Windows: MSVC 2022 x64, use windeployqt for shipping. Linux: install Qt multimedia plugins and parec (PulseAudio or PipeWire-Pulse). Mac capture requires macOS 14.2+ and permission. BeatBuddy listens to system output by default after the first character is installed and on subsequent launches. Clear **Advanced settings → Audio & App → On launch** to opt out. **Listen / stop** controls the current session. Opening a music file at launch takes priority.

Build in a fresh directory. The default build contains no character assets. Use -DBEATBUDDY_BUNDLE_ART=ON only for private previews. Select styles from the Dances tab. Run the application from the build directory and import your own character pack.

## Portable release builds

The desktop workflow opts into the in-app installer with `-DBEATBUDDY_PORTABLE_UPDATE=ON`. Keep it off for developer previews, Steam and package-manager builds. An older release with a browser-only update button needs one manual upgrade to a build with the installer.

On Windows and Linux extract the entire `BeatBuddy` directory, including its hidden `.beatbuddy-portable` marker, into a location writable by the current user. Keep personal files and linked character folders outside this directory. On macOS install the complete `BeatBuddy.app` bundle in a writable location. The CI bundle uses ad hoc signing. For public Mac distribution, arrange Developer ID signing and notarization before creating the final archive.

After release approval, attach the inner archives to the matching stable GitHub release. Keep their original names and top-level directories.

| Asset | Root |
| --- | --- |
| `BeatBuddy-Windows-x64.zip` | `BeatBuddy/` |
| `BeatBuddy-Linux-x64.tar.gz` | `BeatBuddy/` |
| `BeatBuddy-macOS-arm64.zip` | `BeatBuddy.app/` |
| `BeatBuddy-macOS-x64.zip` | `BeatBuddy.app/` |

Verify the SHA-256 of each final archive against the corresponding GitHub release asset's `digest` before publishing. The installer relies on GitHub release metadata over HTTPS. A digest checks file integrity and cannot protect against a compromised publisher account.

## Optional footwork

A skin may add a `footwork` array of 32, 48, 64, 80, 96, 112 or 128 relative transparent PNG paths alongside `frames`. Use the same scale and foot line as the base poses. The first 16 provide running man, heel/toe, kicks and turn poses in groups of four. The next 16 provide eight groove poses, four turn views and four back-kick transitions. The extended set adds 16 Jumpstyle frames in four groups of four for crossover kicks, heel taps, scissors and turning kicks. See `footwork.h` for sequence order and mirroring. The extra frames enable Jumpstyle in place of Jump for that skin. Dab keeps its own sequence. Skins without the array retain the original routines.

Launch with `--skin "Name" --dance Shuffle` to select the dancer and routine. Scroll the top bar or click a neighbouring tab to switch sections. Select cards to preview changes. Use Appearance to change colour and size. Under Accents, check any combination of effects. Choose Off to clear them all. Flying notes detach from the dancer as they appear.

**Advanced settings** includes intensity and performance. Relaxed softens peaks and Energetic brings up quiet movement while keeping the same beat clock. Auto targets about 60 FPS during playback and about 30 FPS with five or more dancers or a power-saving signal (on Linux, a discharging battery). Eco and Smooth override this choice. Idle updates use 10 FPS.

## Streaming

Enable **OBS window** in Advanced settings. Capture **BeatBuddy OBS** as a window source. This shows the selected dancer with effects, without the overlay controls. Drag to move it. Right-click to switch between transparent and green backgrounds if your capture setup needs a chroma key. The window clears when the dancer hides. Disable the option to close it.

## Sending one character

Use **Characters → Export selected** to save a single .bbpack. On another device with this native version, use **Characters → Import**. The app stores a validated copy in its application data directory. The source file can then be moved. Duplicate names are rejected. **Load folder** continues to link a pack.json directory in place.

The BBP1 container stores a UTF-8 name, display scale and ordered PNG frames. No source folders, scripts, audio, credentials or other skins are included. Pack files contain the rendered assets at runtime resolution. Keep original sources for editing. The 64-entry footwork extension adds shuffle. The 80-entry variant adds eight directional Dab drawings followed by eight Tecktonik drawings. The 96-entry variant adds sixteen Industrial poses for guards, strikes, turns and overhead accents. The 112-entry variant adds four groups of four for weight shifts, sweeps, headbangs and pivots. It requires a build with expanded Industrial support. The 128-entry set appends eight Headbanging and eight Caramelldansen poses. Freestyle weaves accents into a Shuffle glide for 143- and 159-frame packs. See archive.h and footwork.h for ordering.

For a character-free build, configure a **fresh build directory** with `-DBEATBUDDY_BUNDLE_ART=OFF`. Never reuse a bundle with previously copied resources. On first launch without any installed packs, choose a .bbpack. To run the import smoke test without changing your installed characters, use `BeatBuddy --check --pack /path/to/file.bbpack`.

On macOS 14.2 or later, open **Advanced settings → All apps** beside Listen / stop. Choose **Only** or **Exclude** and a running app. Live capture follows the selected bundle and checks for audio processes inside its app directory. Only waits for a matching client to start. For WebKit helpers running outside the app directory, BeatBuddy uses an optional macOS process ownership lookup. If unavailable, direct app matching still works and shared WebKit clients are omitted. Opened music files use the internal player independently.

## Hotkeys

Open **Hotkeys** in Settings to edit, clear or restore shortcuts. Use a letter or digit with at least one of Control, Option/Alt, Command or Super. On macOS the defaults are Control + Option + Command with P for pause/resume, H for hide/show, S for settings and X for quit. On Windows and Linux use Ctrl + Alt with P, H or S and Ctrl + Alt + Shift + Q to quit. Live pause stops capture and resumes listening on the next press. Local file playback resumes from its paused position.

Global shortcuts use macOS Carbon, Windows RegisterHotKey or X11 when built with X11 development headers and running on xcb. Other sessions, including native Wayland, use application shortcuts while BeatBuddy is active. The editor shows the current scope and unavailable bindings.

With multiple dancers, choose the instance in Options. Only that dancer responds to mouse input, and the global lock still disables all interaction. By default dance and visualizer selections affect the selected instance. Uncheck the scope box to apply the next dance or visualizer choice to everyone. New dancers copy the current styles. Extras last for the session and the main dancer keeps its preferences across launches.

See [silent music regression tests](MUSIC_TESTS.md) for local multi-track checks.

## Optional notebook reaction

Enable **Advanced settings → Take notes during speech (beta)** for a pack with notebook artwork. The reaction needs at least 15 seconds of conversation-like audio. It alternates short writing sequences with listening poses. Audio analysis stays on the device and uses the existing playback signal. Singing, sparse music or tightly compressed speech can confuse it. This experiment is off by default.

A 299-frame skin can add a parallel `notebook` array of six relative PNG paths in pack.json. Use the same scale and foot line for drawing the book, opening it, three writing poses and a thinking pose. Export stores those six extra frames after the regular 299. Older builds cannot import a 305-frame archive.

## Settings in 0.15

The first pack import shows a skippable tour. The installed version appears beside the Advanced settings link. On normal startup and every 24 hours while running, BeatBuddy requests the latest stable release metadata from GitHub. The background check never downloads or installs a package. On supported portable builds, **Check updates** changes to **Update app** when a newer verified package is available. Clicking it rechecks availability and asks before installing and restarting. Manual checking remains available after a network failure.

Internal playback uses a continuous beat clock for sustained tempo changes in tracks at least 48 seconds long. Shorter clips keep the fixed tempo estimate.
