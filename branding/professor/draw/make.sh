#!/usr/bin/env bash
# Draws the professor's moves again (about 40 minutes on an M4) and packs them
# as animated WebP into branding/professor. Needs clang or gcc, zlib and WebP's
# tools (cwebp, img2webp; "brew install webp").
#
#   branding/professor/draw/make.sh [MOVE...]     all of them without names
#
# 36 pictures a move, 12 a second, 360 pixels: the card shows him 176 points tall.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=$(dirname "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
c++ -O3 -ffast-math -std=c++17 "$here/prof.cpp" -lz -pthread -o "$work/prof"
[ $# -gt 0 ] || set -- sad waiting sleepy books surprised happy thinking talking calm hello idea watch draws reads
for move in "$@"; do
    "$work/prof" "$work/$move" ink,pen 6 360 2 none "$move*36"
    for style in ink pen; do
        dir="$work/$move-$style"; mkdir -p "$dir"
        for f in $(seq 0 35); do
            cwebp -quiet -lossless -z 1 -exact -crop $((f % 6 * 360)) $((f / 6 * 360)) 360 360 \
                "$work/$move-$style.png" -o "$dir/$(printf %02d "$f").webp"
        done
        img2webp -loop 0 -min_size -lossy -q 55 -m 6 -d 83 "$dir"/*.webp -o "$out/$move-$style.webp" > /dev/null
    done
    echo "$move"
done
