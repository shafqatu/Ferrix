#!/bin/sh
# Ferrix Dictionary's Icelandic add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-isl-eng.index /usr/share/dictd/freedict-isl-eng.dict.dz "$D/"
