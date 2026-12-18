set -eu
app=BeatBuddy.app/Contents/MacOS/Dancer
test -x "$app" || { echo "BeatBuddy build missing"; exit 1; }
"$app" --check-ui | grep 'shared audio and independent windows OK'
