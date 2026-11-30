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
  rsync -a --delete --chown=root:root '$ROOT/src/' '$WORK/src/'
  rsync -a --delete --chown=root:root '$ROOT/branding/' '$WORK/branding/'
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

mkdir -p "$ROOT/out/$TARGET"
rm -f "$ROOT/out/$TARGET"/*.raw
limactl shell "$VM" -- sudo bash -euo pipefail -c "
  find '$WORK/mkosi.output' -maxdepth 1 -type f -name '*.raw' -exec cp --sparse=always {} '$ROOT/out/$TARGET/' \;
"
ls -lh "$ROOT/out/$TARGET"
