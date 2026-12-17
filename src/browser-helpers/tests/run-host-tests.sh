#!/bin/sh
# Build what the browser socket's tests need and run them on a private session bus.
#   tests/run-host-tests.sh BUILD_DIR
# BUILD_DIR: configured with -DFERRIX_KEYRING_TEST_HOOKS=ON and
# FERRIX_ONLY="keyring;passwords-firefox;downloads-firefox;browser-helpers"
# (never a folder whose programs go into an image: its keyring takes test switches).
set -eu
build=${1:?usage: run-host-tests.sh BUILD_DIR}
here=$(cd "$(dirname "$0")" && pwd)
ninja -C "$build" ferrix-browser-host-test ferrix-browser-shim ferrix-browser-extensions ferrix-passwords-bridge \
    ferrix-downloads-bridge-test ferrix-downloads-fake ferrix-keyring ferrix-keyring-tests
exec dbus-run-session -- python3 "$here/host_test.py" "$build"
