#!/bin/sh
# Ferrix Dictionary's Swedish add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-swe.index /usr/share/dictd/freedict-eng-swe.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-swe-eng.index /usr/share/dictd/freedict-swe-eng.dict.dz "$D/"
