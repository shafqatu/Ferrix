#!/bin/sh
# Ferrix Dictionary's Dutch add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-nld.index /usr/share/dictd/freedict-eng-nld.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-nld-eng.index /usr/share/dictd/freedict-nld-eng.dict.dz "$D/"
