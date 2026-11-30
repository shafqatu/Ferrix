#!/usr/bin/env bash
# Check the QML of the shell, greeter and Ferrix apps with qmllint (in the build VM, which has
# Qt 6.8) before spending a build on it. The Ferrix.Ui/Ferrix.Shell/Ferrix.Greeter
# modules are resolved from the last arm64 build's generated qmldir files.
# Usage: scripts/lint.sh
set -euo pipefail

VM=ferrix-build
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
QML_BUILD=/var/tmp/ferrix/arm64/mkosi.builddir/debian~trixie~arm64/ferrix/qml

limactl shell "$VM" -- bash -euo pipefail -c "
  cd '$ROOT/src'
  [ -d '$QML_BUILD' ] || { echo 'No arm64 build yet: run scripts/build.sh arm64 first.' >&2; exit 2; }
  /usr/lib/qt6/bin/qmllint -I '$QML_BUILD' --compiler disable \
    --unqualified disable --unused-imports disable \
    \$(find ui shell greeter files notes -name '*.qml')
"
