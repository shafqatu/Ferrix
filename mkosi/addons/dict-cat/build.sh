#!/bin/sh
# Ferrix Dictionary's Catalan add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-cat.index /usr/share/dictd/freedict-eng-cat.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-cat-eng.index /usr/share/dictd/freedict-cat-eng.dict.dz "$D/"
