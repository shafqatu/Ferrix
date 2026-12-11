#!/bin/sh
# Ferrix Dictionary's Turkish add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-tur.index /usr/share/dictd/freedict-eng-tur.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-tur-eng.index /usr/share/dictd/freedict-tur-eng.dict.dz "$D/"
