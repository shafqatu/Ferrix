#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# The licences of what's linked into one of the Go programs here, in one file:
# Go puts its libraries into the program itself, and their licences (MIT, BSD,
# ISC…) ask that their words go along with it. Every Debian package a part
# comes from has them in its copyright file.
#   notices.sh GO PACKAGE OUTPUT      (the environment as for "go build")
set -eu
go=$1 package=$2 out=$3
parts=$("$go" list -deps -f '{{if not .Standard}}{{.Dir}}{{end}}' "$package")
debs=$(for d in $parts; do case "$d" in */ferrix.local/*) ;; *) readlink -f "$d" ;; esac; done |
    sort -u | while read -r d; do dpkg-query -S "$d" | head -1 | sed 's/:.*//; s/,.*//'; done | sort -u)
[ -n "$debs" ]
go_deb=$(dpkg-query -S "$(readlink -f "$(command -v "$go")")" | sed 's/:.*//')
{
    echo "$(basename "$package") is Ferrix's own (GPL-3.0-or-later). Linked into it, from Debian's packages:"
    for p in $go_deb $debs; do
        printf '\n\n======== %s %s ========\n\n' "$p" "$(dpkg-query -W -f '${Version}' "$p")"
        cat "/usr/share/doc/$p/copyright"
    done
} > "$out.new"
mv "$out.new" "$out"
