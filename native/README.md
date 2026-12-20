# BeatBuddy native 0.7

Use C++20, CMake and Qt 6.8+ Widgets, Network and Multimedia. `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build --config Release`, `ctest --test-dir build -C Release --output-on-failure`. Set CMAKE_PREFIX_PATH to your Qt installation. On Homebrew use `-DCMAKE_PREFIX_PATH=/opt/homebrew -DQt6Multimedia_DIR=/opt/homebrew/opt/qtmultimedia/lib/cmake/Qt6Multimedia`. Run the resulting BeatBuddy executable (or .app). `--check path/to/song.mp3` adds muted playback. Rebuild after changing packs. Windows: MSVC 2022 x64, use windeployqt for shipping. Linux: install Qt multimedia plugins and parec (PulseAudio or PipeWire-Pulse). Mac capture requires macOS 14.2+ and permission. Use Listen / stop for system output, or open a file.

This branch is local. Do not push its old history. The public repository is separate. Old Swift and Electron builds remain comparison targets. OS desktop behavior, full-screen games, real capture and performance need per-platform verification. All-desktop pinning implemented on Mac only.

## Optional footwork

A skin may add a `footwork` array of 32 or 48 relative transparent PNG paths alongside `frames`. Use the same scale and foot line as the base poses. The first 16 provide running man, heel/toe, kicks and turn poses in groups of four. The next 16 provide eight groove poses, four turn views and four back-kick transitions. The extended set adds 16 Jumpstyle frames in four groups of four for crossover kicks, heel taps, scissors and turning kicks. See `footwork.h` for sequence order and mirroring. The extra frames enable Jumpstyle in place of Jump for that skin. Dab keeps its own sequence. Skins without the array retain the original routines.

Launch with `--skin "Name" --dance Shuffle` to select the dancer and routine. Open Characters & Visualizers to expand the settings window. Select cards to preview changes and use × to collapse the panel.
