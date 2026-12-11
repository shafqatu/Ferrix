#!/bin/sh
# Ferrix Dictionary's Polish add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-pol.index /usr/share/dictd/freedict-eng-pol.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-pol-eng.index /usr/share/dictd/freedict-pol-eng.dict.dz "$D/"
