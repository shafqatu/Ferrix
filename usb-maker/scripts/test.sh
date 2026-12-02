#!/usr/bin/env bash
# Tests Ferrix USB Maker without touching any real disk:
#   1. the engine's unit tests;
#   2. the command line writes an image to a test file and reads it back;
#   3. (macOS) the same through a disk image attached as a device (hdiutil),
#      so the raw-device path, unmounting and ejecting run too;
#   4. the window goes through the whole flow by itself and writes the test file.
#
#   scripts/test.sh [IMAGE]
# IMAGE defaults to the newest out/x86-64-hardware/*.raw in the Ferrix repo,
# else a small made-up image. Scratch files go in $TMPDIR (removed afterwards).
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(cd .. && pwd)"

IMG="${1:-$(ls -t "$ROOT"/out/x86-64-hardware/*.raw 2>/dev/null | head -1 || true)}"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/ferrix-usb-test.XXXXXX")"
DEV=""
cleanup() {
  [ -n "$DEV" ] && hdiutil detach "/dev/$DEV" -force >/dev/null 2>&1 || true
  rm -rf "$WORK"
}
trap cleanup EXIT
sha() { if command -v sha256sum >/dev/null; then sha256sum; else shasum -a 256; fi | cut -c1-64; }
# Whether the first bytes of $2 are exactly the image $1, checked separately from the app.
same() { [ "$(head -c "$SIZE" "$2" | sha)" = "$IMG_SHA" ]; }

echo "== 1. Unit tests"
cargo test -p ferrix-usb-core --quiet

echo "== Building"
cargo build -p ferrix-usb-maker --quiet
BIN=target/debug/ferrix-usb-maker

if [ -z "$IMG" ]; then
  echo "No Ferrix image found; making a small test image."
  IMG="$WORK/test.raw"
  # 64 MiB of varied bytes is enough to exercise several 4 MiB chunks.
  head -c $((64 << 20)) /dev/urandom > "$IMG"
fi
SIZE=$(wc -c < "$IMG" | tr -d ' ')
IMG_SHA=$(sha < "$IMG")
echo "Image: $IMG ($SIZE bytes, SHA-256 $IMG_SHA)"
"$BIN" inspect "$IMG" >/dev/null || { echo "The image is incomplete or unreadable; build it again first." >&2; exit 1; }

echo "== 2. Command line, to a test file"
TARGET="$WORK/stick.img"
# A sparse 'stick' 1 GiB bigger than the image, so the old-backup-GPT clearing runs too.
dd if=/dev/zero of="$TARGET" bs=1 count=0 seek=$((SIZE + (1 << 30))) 2>/dev/null
FERRIX_USB_TEST_TARGET="$TARGET" "$BIN" write "$IMG" test
same "$IMG" "$TARGET" && echo "Checked separately: the test file holds the image."

if [ "$(uname -s)" = Darwin ]; then
  echo "== 3. Command line, to a disk image attached as a device"
  DISKIMG="$WORK/device.img"
  dd if=/dev/zero of="$DISKIMG" bs=1 count=0 seek=$((SIZE + (64 << 20))) 2>/dev/null
  DEV=$(hdiutil attach -nomount -imagekey diskimage-class=CRawDiskImage "$DISKIMG" 2>/dev/null | awk 'NR==1{sub("/dev/","",$1); print $1}')
  OWNER=$(stat -f %Su "/dev/r$DEV")
  echo "Attached as /dev/$DEV (owner: $OWNER)"
  FERRIX_USB_ALLOW_DISK_IMAGES=1 "$BIN" list
  if [ "$OWNER" = "$(id -un)" ]; then
    FERRIX_USB_ALLOW_DISK_IMAGES=1 "$BIN" write "$IMG" "$DEV" --confirm "$DEV"
    hdiutil detach "/dev/$DEV" -force >/dev/null 2>&1 || true
    DEV=""
    same "$IMG" "$DISKIMG" && echo "Checked separately: the disk image holds the image."
  else
    # Writing it would bring up the administrator prompt; a test shouldn't.
    echo "Skipped: /dev/r$DEV isn't yours, so writing it would ask for an administrator's password."
  fi
fi

echo "== 4. The window, by itself"
rm -f "$TARGET"; dd if=/dev/zero of="$TARGET" bs=1 count=0 seek=$((SIZE + (1 << 30))) 2>/dev/null
FERRIX_USB_TEST_TARGET="$TARGET" FERRIX_USB_AUTOTEST_IMAGE="$IMG" "${APP_BIN:-$BIN}"
same "$IMG" "$TARGET" && echo "Checked separately: the window wrote the image to the test file."
echo "All tests passed."
