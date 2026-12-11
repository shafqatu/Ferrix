#!/bin/sh
# Ferrix Dictionary's Esperanto add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-epo-eng.index /usr/share/dictd/freedict-epo-eng.dict.dz "$D/"
