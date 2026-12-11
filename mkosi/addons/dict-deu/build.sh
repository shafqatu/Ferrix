#!/bin/sh
# Ferrix Dictionary's German add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-deu.index /usr/share/dictd/freedict-eng-deu.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-deu-eng.index /usr/share/dictd/freedict-deu-eng.dict.dz "$D/"
