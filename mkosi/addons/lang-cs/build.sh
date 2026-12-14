#!/bin/sh
# Czech for Firefox and Ferrix Office (made by scripts/language-addons.py): the files of
# firefox-esr-l10n-cs and libreoffice-l10n-cs from the build root, nothing else.
set -eu
for p in firefox-esr-l10n-cs libreoffice-l10n-cs; do
    dpkg-query -L "$p" | while IFS= read -r f; do
        case "$f" in /usr/share/doc/*|/usr/share/lintian/*|/usr/share/bug/*) continue ;; esac
        if [ -L "$f" ] || [ -f "$f" ]; then
            mkdir -p "/out$(dirname "$f")"
            cp -a "$f" "/out$f"
        fi
    done
done
