#!/bin/bash
# Builds Ferrix for Mac: mac/dist/Ferrix.app (and Ferrix-for-Mac-<version>.zip with --zip).
#   mac/scripts/build.sh [--zip]
# Needs Xcode's command line tools (swiftc) and Rust (cargo). Signed ad hoc,
# like USB Maker: the website's download page shows the "Open Anyway" steps.
# The app's window runs on Apple silicon only; it's built for Intel Macs too
# so they see a page that says so instead of an error.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$here/.." && pwd)
version=${FERRIX_MAC_VERSION:-0.9.0}
build=${FERRIX_MAC_BUILD:-$(git -C "$root" rev-list --count HEAD 2>/dev/null || echo 1)}
out="$here/dist"
app="$out/Ferrix.app"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

echo "Ferrix for Mac $version ($build)"
rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Helpers" "$app/Contents/Resources/ui"

# The helper: downloads, checks and unpacks Ferrix (USB Maker's engine)
echo "· the helper (Rust)"
(cd "$here/fetch" && FERRIX_RELEASES_REPO=${FERRIX_RELEASES_REPO:-shafqatu/Ferrix} cargo build --release --quiet)
cp "$here/fetch/target/release/ferrix-mac-fetch" "$app/Contents/Helpers/"

# The app: Apple silicon and Intel, joined
echo "· the app (Swift)"
for arch in arm64 x86_64; do
    xcrun swiftc -O -target "$arch-apple-macos14" -module-name Ferrix -o "$work/Ferrix-$arch" "$here"/Ferrix/*.swift
done
lipo -create -output "$app/Contents/MacOS/Ferrix" "$work/Ferrix-arm64" "$work/Ferrix-x86_64"
sed -e "s/@VERSION@/$version/" -e "s/@BUILD@/$build/" "$here/Ferrix/Info.plist" > "$app/Contents/Info.plist"
printf 'APPL????' > "$app/Contents/PkgInfo"
cp "$root/usb-maker/src-tauri/icons/icon.icns" "$app/Contents/Resources/Ferrix.icns"

# The pages: USB Maker's look kit (themes, fonts, pictures) and the Mac's own
echo "· the pages"
ui="$app/Contents/Resources/ui"
cp -R "$root/usb-maker/ui/fonts" "$root/usb-maker/ui/look" "$ui/"
cp "$root/usb-maker/ui/style.css" "$root/usb-maker/ui/themes.js" "$root/usb-maker/ui/mark-metal.svg" "$ui/"
cp "$here/ui/"*.html "$here/ui/"*.js "$ui/"

# Signed ad hoc, the helper first, with the right to run virtual machines
echo "· signing (ad hoc)"
codesign --force --sign - --options runtime --timestamp=none "$app/Contents/Helpers/ferrix-mac-fetch"
codesign --force --sign - --options runtime --timestamp=none --entitlements "$here/Ferrix/Ferrix.entitlements" "$app"
codesign --verify --deep --strict "$app"

# The download: Ferrix-for-Mac-<version>.zip, the name scripts/publish.sh and
# the website (website/build.py) look for in a release
if [ "${1:-}" = "--zip" ]; then
    zip="$out/Ferrix-for-Mac-$version.zip"
    rm -f "$out"/Ferrix-for-Mac-*.zip
    ditto -c -k --keepParent "$app" "$zip"
    echo "Made $zip ($(du -h "$zip" | cut -f1))"
fi
echo "Made $app ($(du -sh "$app" | cut -f1))"
