#!/usr/bin/env bash
# Write a Ferrix image to a USB stick, on macOS.
# Usage:
#   scripts/usb.sh                   list external disks
#   scripts/usb.sh diskN [target]    write out/<target>/ to /dev/diskN
#                                    (target defaults to x86-64-hardware)
#
# EVERYTHING ON THE STICK IS ERASED. To keep you from erasing the wrong disk,
# the script only accepts an external, physical, whole disk that is not the
# startup disk, refuses disks over 300 GB (set FERRIX_USB_ALLOW_LARGE=1 to
# override), shows what is on the disk, and asks you to type its name.
set -euo pipefail

[ "$(uname -s)" = Darwin ] || {
  echo "This script is for macOS. On Linux: sudo dd if=IMAGE of=/dev/sdX bs=4M conv=fsync status=progress" >&2
  exit 1
}

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DISK="${1:-}"
TARGET="${2:-x86-64-hardware}"
LARGE=300000000000   # 300 GB

gb() { awk -v n="$1" 'BEGIN { printf "%.1f GB", n / 1e9 }'; }
refuse() { echo "Refusing /dev/$DISK: $1" >&2; echo "Nothing was written." >&2; exit 1; }

if [ -z "$DISK" ]; then
  echo "External disks:"
  diskutil list external physical || true
  echo
  echo "Plug in the USB stick, find it above (for example /dev/disk4), then run:"
  echo "  scripts/usb.sh disk4 [$TARGET]"
  exit 0
fi

DISK="${DISK#/dev/}"
DISK="${DISK#r}"
[[ "$DISK" =~ ^disk[0-9]+$ ]] || { echo "Give a whole disk like disk4, not a partition like disk4s1." >&2; exit 1; }
[ -t 0 ] || refuse "this script must be run by a person in a terminal"

IMG="$(ls -t "$ROOT/out/$TARGET"/*.raw 2>/dev/null | head -1 || true)"
[ -n "$IMG" ] || { echo "No image in out/$TARGET. Build it first, for example: scripts/build.sh x86-64 hardware" >&2; exit 1; }

INFO="$(mktemp)"
trap 'rm -f "$INFO"' EXIT
diskutil info -plist "/dev/$DISK" > "$INFO" 2>/dev/null || { echo "There is no /dev/$DISK." >&2; exit 1; }
get() { plutil -extract "$1" raw -o - "$INFO" 2>/dev/null || true; }

[ "$(get WholeDisk)" = true ]          || refuse "it is not a whole disk"
[ "$(get Internal)" = false ]          || refuse "it is an internal disk"
[ "$(get VirtualOrPhysical)" != Virtual ] || refuse "it is a virtual disk (disk image or APFS container)"
BOOT_DISK="$(diskutil info -plist / | plutil -extract ParentWholeDisk raw -o - - 2>/dev/null || true)"
[ "$BOOT_DISK" != "$DISK" ]            || refuse "it holds this Mac's startup volume"

SIZE="$(get TotalSize)"; [ -n "$SIZE" ] || SIZE="$(get Size)"
IMG_SIZE="$(stat -f %z "$IMG")"
[ "${SIZE:-0}" -ge "$IMG_SIZE" ]       || refuse "it is smaller ($(gb "${SIZE:-0}")) than the image ($(gb "$IMG_SIZE"))"
if [ "$SIZE" -gt "$LARGE" ] && [ "${FERRIX_USB_ALLOW_LARGE:-0}" != 1 ]; then
  refuse "it is $(gb "$SIZE"), which is big for a USB stick. If you are sure, run again with FERRIX_USB_ALLOW_LARGE=1"
fi

echo
echo "About to ERASE /dev/$DISK and write Ferrix to it."
echo "  Disk:   $(get MediaName) ($(get BusProtocol)), $(gb "$SIZE")"
echo "  Now on it:"
diskutil list "/dev/$DISK" | tail -n +2 | sed 's/^/    /'
echo "  Image:  $IMG ($(gb "$IMG_SIZE"))"
echo
read -r -p "Type $DISK to erase it, or anything else to stop: " ANSWER
[ "$ANSWER" = "$DISK" ] || { echo "Stopped. Nothing was written."; exit 1; }

diskutil unmountDisk "/dev/$DISK"
echo "Writing. sudo will ask for your Mac password."
# The raw device (rdisk) is much faster than the buffered one.
sudo dd if="$IMG" of="/dev/r$DISK" bs=4m status=progress
sync
diskutil eject "/dev/$DISK" || true

cat <<'EOF'

Done. To boot Ferrix on a PC:
  1. Turn Secure Boot off in the firmware settings (Ferrix isn't signed yet).
  2. Plug in the stick and open the boot menu while the PC starts:
     usually F12 (Dell, Lenovo, Gigabyte), F11 (MSI), F8 (ASUS), F9 or Esc (HP).
  3. Choose the USB stick (the UEFI entry).
Ferrix starts as root with no password: development builds only.
For Wi-Fi: iwctl station wlan0 scan, then iwctl station wlan0 connect "NAME".
EOF
