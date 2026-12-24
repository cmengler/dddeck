#!/bin/sh
# Builds the simulator and writes a PNG of every screen the panel can show into ./shots, the
# same pictures with the touch targets framed into ./shots/targets, and what the simulator's
# checks found (text cut off, buttons too small) into ./shots/checks.txt.
#
#   tools/shots.sh            480x272, into ./shots
#   tools/shots.sh all        the screens, the settings web page in each of its states
#                             (./shots/web), and ./shots/index.html to look at it all
set -e
cd "$(dirname "$0")/.."
pio run -e sim -s

out=shots
mkdir -p "$out/targets"
rm -f "$out"/*.png "$out"/*.bmp "$out"/targets/*.png "$out"/targets/*.bmp "$out"/checks.txt
.pio/build/sim/program --shots "$out" > "$out/run.log" || { tail -5 "$out/run.log"; exit 1; }
python3 tools/bmp2png.py "$out"/*.bmp "$out"/targets/*.bmp
echo "wrote $(ls "$out"/*.png | wc -l | tr -d ' ') screenshots to $out/; $(tail -1 "$out/run.log")"

if [ "$1" = all ]; then
  mkdir -p shots/web
  rm -f shots/web/[0-9]-*.html
  .pio/build/sim/program --web shots/web > /dev/null
  python3 tools/sheet.py shots
fi
