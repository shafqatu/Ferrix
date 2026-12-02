#!/usr/bin/env bash
# Build a Ferrix image inside the build VM and copy it to out/<target>/.
# Usage: scripts/build.sh [arm64|x86-64] [profile]
#   scripts/build.sh arm64              VM image        -> out/arm64/
#   scripts/build.sh x86-64 hardware    USB/real PC     -> out/x86-64-hardware/
# Profiles live in mkosi/mkosi.profiles/.
set -euo pipefail

ARCH="${1:-arm64}"
PROFILE="${2:-}"
case "$ARCH" in
  arm64|x86-64) ;;
  *) echo "Architecture must be arm64 or x86-64" >&2; exit 1 ;;
esac

VM=ferrix-build
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
if [ -n "$PROFILE" ] && [ ! -e "$ROOT/mkosi/mkosi.profiles/$PROFILE" ] && [ ! -e "$ROOT/mkosi/mkosi.profiles/$PROFILE.conf" ]; then
  echo "No profile '$PROFILE' in mkosi/mkosi.profiles/" >&2; exit 1
fi
TARGET="$ARCH${PROFILE:+-$PROFILE}"
PROFILE_ARG="${PROFILE:+--profile=$PROFILE}"

# Build on the VM's own disk: faster than the shared folder, and it keeps
# file ownership inside the image correct. mkosi uses the mkosi.cache/ and
# mkosi.output/ folders it finds next to the config.
WORK="/var/tmp/ferrix/$TARGET"

limactl shell "$VM" -- sudo bash -euo pipefail -c "
  mkdir -p '$WORK/mkosi.cache' '$WORK/mkosi.output'
  rsync -a --delete --chown=root:root --exclude mkosi.cache --exclude mkosi.output --exclude mkosi.builddir --exclude src '$ROOT/mkosi/' '$WORK/'
  # Ferrix's own programs, compiled into the image by mkosi.build.chroot.
  # Compared by content, and without keeping the files' times: a copied file
  # is newer than the last compile even if it was edited just before it, so
  # ninja rebuilds what changed (and only that).
  rsync -rlpgoD --checksum --delete --chown=root:root '$ROOT/src/' '$WORK/src/'
  rsync -rlpgoD --checksum --delete --chown=root:root '$ROOT/branding/' '$WORK/branding/'
  mkdir -p '$WORK/mkosi.builddir'
  # Ferrix's own packages (packages/<name>/) are built into a small apt
  # repository inside mkosi's build sandbox (SandboxTrees=ferrix.sandbox), where
  # apt sees it as an ordinary package source for every image, the initrd too.
  # (mkosi's own mkosi.packages/ folder isn't indexed reliably in mkosi 25.3.)
  # Unsigned for now; release builds will sign it (M9).
  SANDBOX='$WORK/ferrix.sandbox'
  REPO=\"\$SANDBOX/etc/apt/ferrix-repo\"
  mkdir -p \"\$REPO\" \"\$SANDBOX/etc/apt/sources.list.d\"
  for pkg in '$ROOT'/packages/*/; do
    dpkg-deb --root-owner-group --build \"\$pkg\" \"\$REPO/\" >/dev/null
  done
  (cd \"\$REPO\" && apt-ftparchive packages . > Packages && apt-ftparchive release . > Release)
  printf 'Types: deb\nURIs: file:///etc/apt/ferrix-repo\nSuites: ./\nTrusted: yes\n' > \"\$SANDBOX/etc/apt/sources.list.d/ferrix.sources\"
  cd '$WORK'
  mkosi --architecture='$ARCH' $PROFILE_ARG -f build
"

# Make the system partition tight. mkosi sizes it with about 50% empty room;
# instead its file system is shrunk to what it holds plus SPARE_MB, and the
# partition and the image are cut to match. On first boot the partition grows
# to fill the stick or disk it was written to (mkosi.extra/usr/lib/repart.d,
# systemd-repart), and the file system with it (systemd-growfs).
SPARE_MB=300
limactl shell "$VM" -- sudo bash -euo pipefail -c "
  for img in '$WORK/mkosi.output'/*.raw; do
    [ -f \"\$img\" ] && [ ! -L \"\$img\" ] || continue
    # The system partition is the last one
    read -r nr start sectors <<< \"\$(partx -g -o NR,START,SECTORS \"\$img\" | tail -1)\"
    loop=\$(losetup --show -f -o \$((start * 512)) --sizelimit \$((sectors * 512)) \"\$img\")
    e2fsck -fy \"\$loop\" > /dev/null || [ \$? -le 1 ]
    resize2fs -M \"\$loop\" > /dev/null 2>&1
    bs=\$(dumpe2fs -h \"\$loop\" 2> /dev/null | awk -F: '/^Block size/ { print \$2 + 0 }')
    bc=\$(dumpe2fs -h \"\$loop\" 2> /dev/null | awk -F: '/^Block count/ { print \$2 + 0 }')
    mib=\$(( (bs * bc + $SPARE_MB * 1048576 + 1048575) / 1048576 ))
    resize2fs \"\$loop\" \${mib}M > /dev/null 2>&1
    e2fsck -fy \"\$loop\" > /dev/null || [ \$? -le 1 ]
    losetup -d \"\$loop\"
    # The partition table, written again for the shorter image (it ends
    # 1 MiB after the partition, room for the backup table): the same IDs,
    # types, names and flags, the system partition's new size
    table=\$(sfdisk -d \"\$img\" | grep -v '^last-lba:' | sed -E \"/^[^ ]*\$nr :/ s/size= *[0-9]+/size=\$((mib * 2048))/\")
    truncate -s \$(( (start + mib * 2048) * 512 + 1048576 )) \"\$img\"
    echo \"\$table\" | sfdisk --quiet --no-reread --no-tell-kernel \"\$img\" > /dev/null 2>&1
    sfdisk --verify \"\$img\" > /dev/null
    echo \"System partition: \$mib MiB (its files and $SPARE_MB MiB spare); the image is \$(du -h --apparent-size \"\$img\" | cut -f1)\"
  done
"

mkdir -p "$ROOT/out/$TARGET"
rm -f "$ROOT/out/$TARGET"/*.raw
limactl shell "$VM" -- sudo bash -euo pipefail -c "
  find '$WORK/mkosi.output' -maxdepth 1 -type f -name '*.raw' -exec cp --sparse=always {} '$ROOT/out/$TARGET/' \;
"
ls -lh "$ROOT/out/$TARGET"
