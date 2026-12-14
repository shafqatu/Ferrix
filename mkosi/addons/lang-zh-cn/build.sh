#!/bin/sh
# Chinese (Simplified) for Firefox and Ferrix Office (made by scripts/language-addons.py): the files of
# firefox-esr-l10n-zh-cn and libreoffice-l10n-zh-cn from the build root, nothing else.
set -eu
for p in firefox-esr-l10n-zh-cn libreoffice-l10n-zh-cn; do
    dpkg-query -L "$p" | while IFS= read -r f; do
        case "$f" in /usr/share/doc/*|/usr/share/lintian/*|/usr/share/bug/*) continue ;; esac
        if [ -L "$f" ] || [ -f "$f" ]; then
            mkdir -p "/out$(dirname "$f")"
            cp -a "$f" "/out$f"
        fi
    done
done
