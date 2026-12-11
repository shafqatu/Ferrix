#!/bin/sh
# Ferrix Dictionary's Hungarian add-on (made by scripts/dictionary-addons.py):
# FreeDict's dictionaries from the packages in the build root, nothing else.
set -eu
D=/out/usr/share/ferrix/dictionary/freedict
mkdir -p "$D"
install -m 0644 /usr/share/dictd/freedict-eng-hun.index /usr/share/dictd/freedict-eng-hun.dict.dz "$D/"
install -m 0644 /usr/share/dictd/freedict-hun-eng.index /usr/share/dictd/freedict-hun-eng.dict.dz "$D/"
