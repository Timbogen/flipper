#!/bin/sh
# Builds video/build/void.mp4 from the clips in video/footage, then the smaller
# copy for the website. Needs Xcode's tools.
set -e
cd "$(dirname "$0")/.."
B=video/build; mkdir -p $B
sed '/Headless modes/,$d' game/flipper.c > $B/game.inc
swiftc -O -suppress-warnings video/edit.swift -o $B/edit & swift=$!
clang -O2 -w -I site/tools/stub -I game -I $B video/capture.c -lm -o $B/capture
clang -O2 video/music.c -lm -o $B/music
grab() { $B/capture "$2" dump "$3" "$4" "$5" > "$B/$1.raw"; }
grab bump play 640 90 2 & grab ramp play 815 90 1.7 & grab multi multi 262 150 1.5 &
grab raider multi 1945 130 2 & grab drain play 1430 108 2 &
$B/capture space dump 0 150 540 1240 390 > $B/intro.raw & $B/capture space dump 0 210 540 600 330 > $B/outro.raw &
for f in video/footage/*.MOV; do afconvert -f WAVE -d LEI16@48000 -c 1 "$f" "$B/$(basename "$f" .MOV).wav" & done
wait $swift; wait
$B/music $B $B/music.wav
$B/edit video
rm $B/*.raw
swiftc -O -suppress-warnings video/web.swift -o $B/web
$B/web $B/void.mp4 $B/web.mp4 site/assets/void-poster.jpg
cp $B/web.mp4 site/assets/void.mp4
