#!/bin/bash
# The virus check add-on's own programs (scripts/build-addon.sh runs this
# inside a build root with BUILD_PACKAGES, the repository at /src, read only,
# and /out for what goes into the add-on):
#   /usr/libexec/ferrix/ferrix-virus-engine      src/viruscheck/engine/engine.cpp
#   /usr/libexec/ferrix/freshclam                Debian's clamav-freshclam
#   /usr/share/ferrix/viruscheck/version         ClamAV's version, for ferrix-virusd
# and the licences. ClamAV is GPL 2 only, so engine.cpp, linked with it, is
# GPL 2 or later and its own program (it talks to the rest of Ferrix over a socket).
set -euo pipefail
. /src/mkosi/addons/viruscheck/addon.conf
have=$(dpkg-query -W -f '${Version}' libclamav12)
case "$have" in
    "$DRIVER_VERSION"[+-]*) ;;
    *) echo "Debian's ClamAV is $have now: set DRIVER_VERSION in mkosi/addons/viruscheck/addon.conf and Driver in its catalog entry, then test it (src/viruscheck/tests/engine-trial.py)" >&2; exit 1 ;;
esac
E=/out/usr/libexec/ferrix
mkdir -p "$E" /out/usr/share/ferrix/viruscheck /out/usr/share/doc/ferrix-viruscheck
# The same bytes from the same source: no build paths or times in the program
export SOURCE_DATE_EPOCH=1767225600
g++ -std=c++20 -O2 -Wall -Wextra -fPIE -pie -fstack-protector-strong -fstack-clash-protection -D_FORTIFY_SOURCE=3 -D_GLIBCXX_ASSERTIONS \
    -ffile-prefix-map=/src=. -Wl,-z,relro,-z,now -Wl,--build-id=none -s \
    -o "$E/ferrix-virus-engine" /src/src/viruscheck/engine/engine.cpp -lclamav -larchive -pthread
install -m 0755 /usr/bin/freshclam "$E/freshclam"
# Every library both need is in the image or in the add-on (libclamav12 brings its own)
for p in "$E/ferrix-virus-engine" "$E/freshclam"; do
    if ldd "$p" | grep -q 'not found'; then echo "$p: a library is missing" >&2; ldd "$p" >&2; exit 1; fi
done
echo "$DRIVER_VERSION" > /out/usr/share/ferrix/viruscheck/version
# (dpkg leaves /usr/share/doc out in here: the licences from the packages themselves)
licence() {   # PACKAGE
    local v arch deb
    v=$(dpkg-query -W -f '${Version}' "$1"); arch=$(dpkg-query -W -f '${Architecture}' "$1")
    deb="/var/cache/apt/archives/$1_${v//:/%3a}_$arch.deb"
    dpkg-deb --fsys-tarfile "$deb" | tar -xO "./usr/share/doc/$1/copyright" > "/out/usr/share/doc/ferrix-viruscheck/$1.copyright"
}
licence libclamav12
licence clamav-freshclam
licence libmspack0t64
cat > /out/usr/share/doc/ferrix-viruscheck/README <<TXT
ClamAV $have (Cisco and others; GPL 2) from Debian: its library, and freshclam.
ferrix-virus-engine is Ferrix's own program around that library, GPL 2 or later:
src/viruscheck/engine/engine.cpp in Ferrix's source.
TXT
echo "ferrix-virus-engine: $(du -h "$E/ferrix-virus-engine" | cut -f1), ClamAV $have"
