#!/bin/bash
# Draws the screen on the Mac. Needs SDL2 (brew install sdl2) and a finished ./build.sh build (for M5GFX).
set -euo pipefail
cd "$(dirname "$0")"
G=../../.pio/libdeps/stopwatch/M5GFX/src
mkdir -p out/o
cc_() { "$@" -O1 -w -I"$G" $(sdl2-config --cflags); }
i=0
objs=()
while read -r f; do
  o="out/o/$((i++)).o"
  objs+=("$o")
  [ "$o" -nt "$f" ] && continue
  case "$f" in *.c) cc_ clang -c "$f" -o "$o" ;; *) cc_ clang++ -std=c++17 -c "$f" -o "$o" ;; esac
done < <(find "$G" \( -name '*.c' -o -name '*.cpp' \) | sort)
cc_ clang++ -std=c++17 -I../../lib/astro -I../../lib/reading main.cpp astro.cpp ../../src/astro/{horo,ui_common,screen_*}.cpp ../../lib/{astro,reading}/*.cpp "${objs[@]}" $(sdl2-config --libs) -o out/preview
out/preview out
for f in out/*.ppm; do sips -s format png "$f" --out "${f%.ppm}.png" >/dev/null 2>&1 || magick "$f" "${f%.ppm}.png"; rm "$f"; done
ls out/*.png
