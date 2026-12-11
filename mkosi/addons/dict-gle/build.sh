#!/bin/sh
# Ferrix Dictionary's Irish add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-gle.index /usr/share/dictd/freedict-eng-gle.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-gle-eng.index /usr/share/dictd/freedict-gle-eng.dict.dz "$D/"
