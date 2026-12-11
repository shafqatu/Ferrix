#!/bin/sh
# Ferrix Dictionary's Russian add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-rus.index /usr/share/dictd/freedict-eng-rus.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-rus-eng.index /usr/share/dictd/freedict-rus-eng.dict.dz "$D/"
