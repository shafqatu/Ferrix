#!/bin/sh
# Ferrix Dictionary's Latin add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-lat.index /usr/share/dictd/freedict-eng-lat.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-lat-eng.index /usr/share/dictd/freedict-lat-eng.dict.dz "$D/"
