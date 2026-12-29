# BeatBuddy

BeatBuddy is a desktop dancer that reacts to music. Use live system audio or open a music file, then pick a character, visualizer and dance from the gallery.

## Download

Get the [latest release](https://github.com/balovich-matje/beat-buddy/releases/latest). The source ZIP is for developers. **You need a separate .bbpack character file to start.** No character artwork is bundled with the downloads.

- **Windows x64** — extract the entire ZIP and run BeatBuddy.exe from the extracted folder. Keep its DLLs and plugins alongside it.
- **Linux x64** — extract the tar.gz and run ./BeatBuddy from the extracted directory. Target platform is Ubuntu 24.04 with X11 or XWayland. For live listening install pulseaudio-utils and use PulseAudio or PipeWire with PulseAudio compatibility. X11 is recommended for window positioning and click-through support.

Choose a .bbpack on first launch. Use the **Characters** tab footer to import or export a pack or link a folder. Choose **Dances** in the top navigation to preview and select a style. Some packs include extra dances. Use the system tray or menu bar icon to reopen Options when the dancer is locked.

In the development build, click the adjacent tabs or scroll the top bar to switch between Characters, Visualizer, Dances and Appearance. Appearance lets you layer an animated accent over your visualizer. Open **Advanced settings** for audio, performance, intensity and [OBS capture](native/README.md#streaming).

## Create a character

Open this repository in a coding agent and ask it to **create a character following AGENTS.md and Characters/README.md**. The [creator guide](Characters/README.md) covers all ten dances. Use `--dash` for the full 199-frame pack on BeatBuddy 0.11.0 or later. The default 159-frame export supports nine dances on 0.10.0 and later. Use `--v09` for the seven-dance 0.9.0 release. A reference pack is optional.

## Development

The native Qt 6 application supports Windows, Linux and macOS. See [build instructions](native/README.md), [pack format](PACKS.md) and [character tools](Characters/README.md). Code is MIT licensed. Character packs have separate rights.
