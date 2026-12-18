set -eu
cd "$(dirname "$0")/.."
mkdir -p out
for platform in win32 linux; do
 base=.build/runtimes/$platform
 dst=$base/resources/app
 mkdir -p "$dst/Atlas"
 cp portable/*.js portable/index.html portable/package.json "$dst/"
 cp Artwork/Atlas/*.png Artwork/Atlas/pack.json "$dst/Atlas/"
 cp portable/START.txt "$base/"
 if [ "$platform" = win32 ]; then
  if test -f "$base/electron.exe"; then mv "$base/electron.exe" "$base/BeatBuddy.exe"; fi
  (cd "$base" && zip -q -r -FS ../../../out/BeatBuddy-Windows-x64.zip . -x '*/._*' '._*' '*.DS_Store')
 else
  if test -f "$base/electron"; then mv "$base/electron" "$base/BeatBuddy"; fi
  COPYFILE_DISABLE=1 tar --exclude='._*' -czf out/BeatBuddy-Linux-x64.tar.gz -C .build/runtimes linux
 fi
done
