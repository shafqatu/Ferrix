#!/bin/sh
# Ferrix Dictionary's Lithuanian add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-lit.index /usr/share/dictd/freedict-eng-lit.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-lit-eng.index /usr/share/dictd/freedict-lit-eng.dict.dz "$D/"
