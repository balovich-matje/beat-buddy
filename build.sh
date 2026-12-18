set -eu
cd "$(dirname "$0")"
p=BeatBuddy.app/Contents
mkdir -p "$p/MacOS" "$p/Resources"
cp Info.plist "$p/"
swiftc -O main.swift Spectrum.swift Pack.swift Colors.swift Updates.swift -o "$p/MacOS/Dancer"
if test -f Artwork/Atlas/pack.json; then
 mkdir -p "$p/Resources/Builtin"
 cp Artwork/Atlas/*.png Artwork/Atlas/pack.json "$p/Resources/Builtin/"
elif test -d "$p/Resources/Builtin"; then
 printf 'Use an empty build folder for a source-only release.\n' >&2; exit 1
fi
rm -rf "$p/Resources/Characters"
for dir in Characters/*; do
 test -f "$dir/pack.json" || continue
 mkdir -p "$p/Resources/$dir"
 cp "$dir/pack.json" "$dir"/*.png "$p/Resources/$dir/"
done
codesign --force --sign - BeatBuddy.app