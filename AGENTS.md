# BeatBuddy contributor guide

Making an outfit or a character? Read PACKS.md before looking at Swift. Make a folder containing the manifest and transparent sprites, not a fork of the app. Keep the same character identity, scale, ground line and palette throughout. Use original or cleared artwork. Ask the owner before using external services, accounts or credits. The runtime must not require any particular artist tool or account. Validate the folder, preview on light and dark backgrounds and test idle, shuffle, sprint, groove, jump and drop cues. Never stretch sprites between poses. Do not add private workflow logs, credentials, user media or third-party artwork to commits.

Core: main.swift owns beat analysis, playback, overlay and controls. Keep audio analysis shared and character data portable. Build via sh build.sh. Use local, cleared audio for playback tests. Preserve the existing bundle identifier when updating macOS builds. Publication is a separate approval step.
