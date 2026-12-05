#!/bin/bash
# run-tests.sh [BUILD] : Ferrix Phone's tests in the build VM, from a test build
# (cmake -DFERRIX_PHONE_TESTING=ON; default /var/tmp/ferrix-dev-nx-ph/build):
#   1. ferrix-phone-unit: ANCS, bMessages and vCards, the pairing key, the vault
#   2. test_phone.py: the bridge and the engine on a private session bus against
#      peer.py, a pretend Android phone (KDE Connect protocol 8)
set -u
B=${1:-/var/tmp/ferrix-dev-nx-ph/build}/phone
T=$(mktemp -d /tmp/ferrix-phone-test.XXXXXX)
trap 'pkill -x ferrix-phone-br 2>/dev/null; pkill -x ferrix-phone-en 2>/dev/null; rm -rf "$T"' EXIT
echo "== unit"
"$B/ferrix-phone-unit" || exit 1
echo "== against a pretend phone"
mkdir -p "$T/home" "$T/run" && chmod 700 "$T/run"
export HOME="$T/home" XDG_RUNTIME_DIR="$T/run" PHONE_HOME="$T/phone" FERRIX_PHONE_OWNER=Alex
export FERRIX_PHONE_ENGINE="$B/ferrix-phone-engine" FERRIX_PHONE_OBEXD=/nonexistent
export FERRIX_PHONE_TEST_KEY=$(head -c 32 /dev/urandom | od -An -tx1 | tr -d ' \n')
export QT_LOGGING_RULES="qt.network.ssl.warning=false"
dbus-run-session -- bash -c "
  '$B/ferrix-phone-bridge' > '$T/bridge.log' 2>&1 &
  python3 -u '$(dirname "$0")/test_phone.py'; rc=\$?
  kill %1 2>/dev/null; wait
  exit \$rc"
rc=$?
if [ $rc != 0 ]; then echo "--- bridge and engine said:"; tail -40 "$T/bridge.log"; fi
exit $rc
