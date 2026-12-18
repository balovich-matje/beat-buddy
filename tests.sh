#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
tmp="$(mktemp -d "${TMPDIR:-/tmp}/beat-buddy-packs.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
swiftc -warnings-as-errors Pack.swift PackTests.swift -o "$tmp/pack-tests"
"$tmp/pack-tests"
swiftc -O Spectrum.swift SpectrumTests.swift -o "$tmp/spectrum-tests"
"$tmp/spectrum-tests"
