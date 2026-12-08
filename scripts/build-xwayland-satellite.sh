#!/usr/bin/env bash
# Build xwayland-satellite (a rootless X server for apps that only draw with
# X11, run inside Linux boxes that ask for it: Lockers' "Apps that need
# X11", src/lockers/ferrix-box-x11) from its own source into a Debian
# package for one architecture, kept in out/prebuilt/:
#   out/prebuilt/ferrix-xwayland-satellite_<version>-0ferrix1_<arm64|amd64>.deb
# scripts/build.sh adds it to Ferrix's own package repository and the image
# when it's there; without it the image builds as before and Lockers says
# the X11 switch isn't available in this copy of Ferrix.
# The build runs in the build VM, in a throwaway Debian 13 root made by mkosi
# (mkosi/xwayland-satellite/), never in an image, with Debian 13's rustc 1.85
# (xwayland-satellite's rust-version). arm64 builds natively in the build VM;
# x86-64 would build in an emulated root (slow: run it by hand, overnight).
#
# Usage: scripts/build-xwayland-satellite.sh ARCH    (arm64 or x86-64)
#
# The source is the release tag's tarball (the tag is SSH-signed by its
# author; GitHub shows it verified), checked against the SHA-256 below; the
# crates are fetched by `cargo vendor` and checked against Cargo.lock's
# checksums, then the build is --locked --offline. A new version: change
# VERSION, COMMIT and SHA256 (from the tag's tarball) and check the crates'
# licences in the package's crates.txt.
#
# Environment: FERRIX_BUILD_BY=<name> (shown to whoever waits for the build
# lock); FERRIX_BUILD_LOCK_HELD=1 when scripts/build.sh calls it.
set -euo pipefail

VERSION=0.8.3
# The commit the signed tag v0.8.3 points at, for the record
COMMIT=b83eab900644e4c7c77982ce3d44cb490f0c5e1d
SHA256=8b32873d7d740143ce9efa3cfb43c17d0176b89d2e8ffaa497db709f154fc478
URL="https://github.com/Supreeeme/xwayland-satellite/archive/refs/tags/v$VERSION.tar.gz"
VM=ferrix-build
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

ARCH="${1:-}"
case "$ARCH" in
    arm64) DEBARCH=arm64 ;;
    x86-64) DEBARCH=amd64 ;;
    *) sed -n '2,27p' "$0" >&2; exit 1 ;;
esac
OUT="$ROOT/out/prebuilt"
DEB="ferrix-xwayland-satellite_${VERSION}-0ferrix1_${DEBARCH}.deb"
mkdir -p "$OUT"

# One build at a time in the VM (the same lock as scripts/build.sh)
if [ "${FERRIX_BUILD_LOCK_HELD:-0}" != 1 ]; then
    LOCK="$ROOT/out/.build.lock"
    waited=no
    while ! mkdir "$LOCK" 2>/dev/null; do
        holder=$(cat "$LOCK/owner" 2>/dev/null || true)
        pid=${holder%% *}
        if [ -n "$pid" ] && ! kill -0 "$pid" 2>/dev/null; then rm -rf "$LOCK"; continue; fi
        [ "$waited" = yes ] || echo "Waiting for the build that is running (${holder#* })" >&2
        waited=yes
        sleep 30
    done
    trap 'rm -rf "$LOCK"' EXIT
    echo "$$ xwayland-satellite $VERSION for $ARCH, by ${FERRIX_BUILD_BY:-unknown}, since $(date '+%H:%M')" > "$LOCK/owner"
    while limactl shell "$VM" -- pgrep -x mkosi > /dev/null 2>&1; do
        [ "$waited" = yes ] || echo "Waiting for the mkosi build already running in $VM" >&2
        waited=yes
        sleep 30
    done
fi

W=/var/tmp/ferrix-xwayland-satellite
MKARCH=$([ "$ARCH" = x86-64 ] && echo "--architecture=x86-64" || true)
limactl shell "$VM" -- sudo bash -euo pipefail -c "
    mkdir -p '$W/build' '$W/cache' '$W/out' '$W/workspace'
    cd '$W'
    # The source, once, checked
    if [ ! -f 'xws-$VERSION.tar.gz' ] || ! echo '$SHA256  xws-$VERSION.tar.gz' | sha256sum -c --quiet; then
        rm -f 'xws-$VERSION.tar.gz.part'
        curl -fsSL --proto '=https' -o 'xws-$VERSION.tar.gz.part' '$URL'
        echo '$SHA256  xws-$VERSION.tar.gz.part' | sha256sum -c --quiet || { echo 'xwayland-satellite source: wrong checksum' >&2; exit 1; }
        mv 'xws-$VERSION.tar.gz.part' 'xws-$VERSION.tar.gz'
    fi
    rm -rf '$W/src'
    mkdir -p '$W/src'
    tar -xzf 'xws-$VERSION.tar.gz' -C '$W/src' --strip-components=1
    touch '$W/src/.unpacked'
    mkosi -C '$ROOT/mkosi/xwayland-satellite' $MKARCH \
        --build-sources='$W/src:xws,$ROOT/mkosi/xwayland-satellite:ferrix' \
        --workspace-directory='$W/workspace' --cache-directory='$W/cache' \
        --build-directory='$W/build' --output-directory='$W/out' -f build
    deb=\$(find '$W/build' -name '$DEB' -newer '$W/src/.unpacked' | head -n 1)
    [ -n \"\$deb\" ] || { echo 'No $DEB made' >&2; exit 1; }
    cp \"\$deb\" '$OUT/$DEB'
"
ls -l "$OUT/$DEB"
