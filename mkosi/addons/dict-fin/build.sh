#!/bin/sh
# Ferrix Dictionary's Finnish add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-fin.index /usr/share/dictd/freedict-eng-fin.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-fin-eng.index /usr/share/dictd/freedict-fin-eng.dict.dz "$D/"
