#!/bin/sh
# Ferrix Dictionary's Danish add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-dan.index /usr/share/dictd/freedict-eng-dan.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-dan-eng.index /usr/share/dictd/freedict-dan-eng.dict.dz "$D/"
