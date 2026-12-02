#!/bin/sh
# Build what the bridge tests need and run them on a private session bus.
#   tests/run-bridge-tests.sh BUILD_DIR
# BUILD_DIR: configured with FERRIX_ONLY="keyring;passwords-firefox".
set -eu
build=${1:?usage: run-bridge-tests.sh BUILD_DIR}
here=$(cd "$(dirname "$0")" && pwd)
ninja -C "$build" ferrix-passwords-bridge ferrix-keyring ferrix-keyring-tests ferrix-passwords-xpi
exec dbus-run-session -- python3 "$here/bridge_test.py" "$build"
