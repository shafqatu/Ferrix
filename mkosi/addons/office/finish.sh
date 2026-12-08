#!/bin/bash
# The office add-on's last step before packing (scripts/build-addon.sh runs it
# with R, the throwaway root, and UUP, /usr's upper layer). Debian keeps
# LibreOffice's settings (registry/main.xcd, psprint.conf) in /etc behind links
# from /usr; an add-on can only bring /usr, so the files themselves go there.
# main.xcd is Debian's copy of share/.registry/main.xcd (ucf at install).
set -euo pipefail
n=0
while IFS= read -r -d '' link; do
    rel=${link#"$R"}
    target=$(readlink "$link")
    case "$target" in /etc/*) ;; *) continue ;; esac
    src="$R$target"
    if [ "$rel" = /usr/lib/libreoffice/share/registry/main.xcd ] && [ ! -f "$src" ]; then
        src="$R/usr/lib/libreoffice/share/.registry/main.xcd"
    fi
    if [ -f "$src" ]; then
        cp --remove-destination "$src" "$link"
        chmod 644 "$link"
        echo "  $rel: the file from $target"
        n=$((n + 1))
    else
        echo "  $rel -> $target: nothing there" >&2
        exit 1
    fi
done < <(find "$R/usr/lib/libreoffice" -type l -print0)
[ "$n" -gt 0 ] || { echo "  no LibreOffice settings links found" >&2; exit 1; }
# LibreOffice's Java, Python and update-check helpers aren't in the add-on;
# its start-up notes these as missing, harmlessly
