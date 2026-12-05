#!/bin/sh
# Unpacks Debian's packaging (debian/) into the whisper.cpp source folder it's
# run in and applies Debian's patches in their order (see README.md).
set -eu
"${CMAKE:-cmake}" -E tar xJf "$1"
while read -r p; do
    case "$p" in ''|'#'*) continue ;; esac
    patch -p1 --forward -s < "debian/patches/$p"
done < debian/patches/series
