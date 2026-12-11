#!/bin/sh
# Ferrix Dictionary's Italian add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-ita.index /usr/share/dictd/freedict-eng-ita.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-ita-eng.index /usr/share/dictd/freedict-ita-eng.dict.dz "$D/"
