#!/bin/sh
# Ferrix Dictionary's Greek add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-ell.index /usr/share/dictd/freedict-eng-ell.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-ell-eng.index /usr/share/dictd/freedict-ell-eng.dict.dz "$D/"
