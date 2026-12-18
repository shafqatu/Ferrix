#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Makes the help page's proof.wasm (the proof of the code, from src/friend/go:
# the very code the desktop uses), with Go's wasm_exec.js and their licences:
#
#   website/help/build.sh            write them here
#   website/help/build.sh --check    only say whether they're what comes out
#
# It runs in the build VM with Debian's Go and Debian's packages; nothing is
# downloaded. The same sources and the same Go give the same bytes: no paths,
# no build id, no version-control stamp.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
source_dir=$(cd "$here/../../src/friend/go" && pwd)
vm=${FERRIX_VM:-ferrix-build}
new=$(mktemp -d)
trap 'rm -rf "$new"' EXIT

limactl shell "$vm" -- bash -s "$source_dir" > "$new/all.tar" <<'VM'
set -euo pipefail
work=$(mktemp -d /var/tmp/ferrix-help-page.XXXXXX)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/src/ferrix.local" "$work/out"
ln -s "$1" "$work/src/ferrix.local/friend"
cd "$work"
env -u GOFLAGS GO111MODULE=off GOPATH="$work:/usr/share/gocode" GOCACHE=/var/tmp/ferrix-help-page-cache GOTOOLCHAIN=local \
    CGO_ENABLED=0 GOOS=js GOARCH=wasm \
    timeout 900 nice go build -trimpath -buildvcs=false -ldflags "-s -w -buildid=" -o out/proof.wasm ferrix.local/friend/page >&2
goroot=$(go env GOROOT)
cp "$(readlink -f "$goroot/lib/wasm/wasm_exec.js")" out/wasm_exec.js
doc=/usr/share/doc
# One licence's text out of a Debian copyright file: ITS NAME, without the one-space margin
text() { awk -v want="License: $2" '$0 == want { on = 1; next } on && !/^ / { if (seen) exit; on = 0 } on { seen = 1; sub(/^ /, ""); if ($0 == ".") $0 = ""; print }' "$1"; }
version() { dpkg-query -W -f '${Version}' "$1"; }
{
    cat <<TXT
The help page's proof.wasm and wasm_exec.js
===========================================

proof.wasm is Ferrix's own src/friend/go/page and src/friend/go/proof (GPL-3.0-or-later,
https://github.com/shafqatu/Ferrix), made with Debian's Go and linked with the packages
below. wasm_exec.js is Go's own file, unchanged.


1. Go: wasm_exec.js, and Go's runtime and standard library in proof.wasm
   (Debian golang-1.24 $(version golang-1.24-go))
   Copyright 2009 The Go Authors. All rights reserved.
   Copyright 2018 The Go Authors. All rights reserved. (wasm_exec.js)

TXT
    text $doc/golang-1.24-go/copyright BSD-3-clause
    cat <<TXT


2. golang.org/x/crypto: hkdf, nacl/secretbox, salsa20/salsa, internal/poly1305, internal/alias
   (Debian golang-golang-x-crypto-dev $(version golang-golang-x-crypto-dev))
   Copyright 2009 The Go Authors. All rights reserved.

TXT
    text $doc/golang-golang-x-crypto-dev/copyright BSD-3-Clause
    cat <<TXT


3. gospake2: SPAKE2 on Ed25519
   (Debian golang-debian-vasudev-gospake2-dev $(version golang-debian-vasudev-gospake2-dev))
   Copyright 2021 Vasudev Kamath <vasudev@copyninja.info>
   MIT (Expat) or GPL-3; used here under the first:

TXT
    text $doc/golang-debian-vasudev-gospake2-dev/copyright Expat
} > out/LICENSE-go.txt
chmod 644 out/*
tar -C out -cf - proof.wasm wasm_exec.js LICENSE-go.txt
VM
tar -C "$new" -xf "$new/all.tar"
for f in proof.wasm wasm_exec.js LICENSE-go.txt; do
    [ -s "$new/$f" ] || { echo "build.sh: $f came out empty" >&2; exit 1; }
    if [ "${1:-}" = --check ]; then
        cmp -s "$new/$f" "$here/$f" || { echo "build.sh: $f isn't what build.sh makes" >&2; exit 1; }
    else
        cp "$new/$f" "$here/$f"
    fi
done
(cd "$new" && shasum -a 256 proof.wasm wasm_exec.js LICENSE-go.txt)
