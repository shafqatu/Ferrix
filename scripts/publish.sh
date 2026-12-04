#!/usr/bin/env bash
# Ferrix's update folder for any static web host (docs/design.md, "Release
# builds, keys and publishing"). Nothing is uploaded: this makes the folder,
# signs and checks it, and says how to upload it.
#
#   scripts/publish.sh add TARGET VERSION [CHANNEL]
#       Adds a release build's update set (out/<target>-release/updates/VERSION/:
#       /usr, its verity files, the start file, ferrix_VERSION.json and the
#       version's add-ons) to out/publish/<arch>/<CHANNEL>/ (stable by default,
#       or beta), signs the channel's SHA256SUMS with the release keys from the
#       mounted key image (GnuPG: SHA256SUMS.gpg, ML-DSA-65: SHA256SUMS.mldsa),
#       checks every signature and checksum in it, and writes out/publish/MANIFEST.txt.
#       TARGET: arm64 or x86-64 (meaning <arch>-sealed), or a whole target
#       such as x86-64-sealed-hardware.
#   scripts/publish.sh withdraw ARCH VERSION [CHANNEL]
#       Takes VERSION (and its add-ons) out of that channel again.
#   scripts/publish.sh check
#       Checks everything in out/publish/ again (no keys needed).
#   scripts/publish.sh serve [PORT]
#       Serves out/publish/ on http://127.0.0.1:PORT/ (8431) for testing; a
#       QEMU machine reaches it as http://10.0.2.2:PORT/.
#   scripts/publish.sh how [github]
#       How to upload out/publish/ to a static host; "github": the exact gh
#       commands that put each channel onto its GitHub release (when the
#       images were built with FERRIX_UPDATE_URL=https://github.com/OWNER/REPO/releases/download/{arch}-{channel}).
#       Prints only; runs nothing.
#
# --test (before the command) does the same with --release-test builds
# (out/<target>-release-test/) into out/publish-test/, signed with the key
# image they were built with (a TEST RELEASE one, usually).
#
# The layout is what systemd-sysupdate and ferrix-updated read: the image's
# BaseURL is FERRIX_UPDATE_URL/<arch>/ (scripts/build.sh), the channel comes
# after it, and each channel folder holds the files, SHA256SUMS and its two
# signatures. With FERRIX_UPDATE_URL's {arch}-{channel} form (GitHub
# releases, which are flat), each out/publish/<arch>/<channel>/ folder is
# the release <arch>-<channel>'s assets as they are. A channel takes versions of one target only, all built for the
# same address. Files signed with the development keys are refused, and so
# is anything that doesn't check out.
set -euo pipefail

FX_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ROOT="$FX_ROOT"
VM=ferrix-build

# ---------------------------------------------------------------------------
# In the build VM: sign a channel folder, and check one
if [ "${1:-}" = --in-vm ]; then
    shift
    export LC_ALL=C
    sub=$1; DIR=$2; PUB=$3; DEVDIR=$4; ARCH=$5; KEYS=${6:-}
    T=$(mktemp -d -p /dev/shm ferrix-publish-check.XXXXXX)
    trap 'rm -rf "$T"' EXIT
    files() { (cd "$DIR" && find . -maxdepth 1 -type f \( -name 'ferrix_*.xz' -o -name 'ferrix_*.json' -o -name 'addon-*.xz' -o -name 'addon-*.json' \) -printf '%f\n' | sort); }
    if [ "$sub" = sign ]; then
        case "$KEYS" in /run/ferrix-release-??????) ;; *) echo "No release keys loaded" >&2; exit 1 ;; esac
        (cd "$DIR" && files | xargs -r sha256sum > SHA256SUMS)
        h=$(mktemp -d "$KEYS/gnupg.XXXXXX")
        gpg --homedir "$h" --batch --quiet --import "$KEYS/updates-signing.asc"
        gpg --homedir "$h" --batch --yes --detach-sign --output "$DIR/SHA256SUMS.gpg" "$DIR/SHA256SUMS"
        gpgconf --homedir "$h" --kill all 2> /dev/null || true
        rm -rf "$h"
        openssl pkeyutl -sign -inkey "$KEYS/mldsa.key" -rawin -in "$DIR/SHA256SUMS" -out "$DIR/SHA256SUMS.mldsa" \
            -pkeyopt context-string:ferrix-updates
        echo "Signed SHA256SUMS ($(grep -c . "$DIR/SHA256SUMS") files): GnuPG and ML-DSA-65"
        exit 0
    fi
    # --- check
    fail=0
    bad() { echo "  REFUSED: $*" >&2; fail=1; }
    CRT="$PUB/ferrix-secureboot.crt"
    crtfpr=$(openssl x509 -in "$CRT" -noout -fingerprint -sha256 | sed 's/.*=//; s/://g' | tr 'A-F' 'a-f')
    gpgfpr=$(sed -n 's/^GPG_FPR=//p' "$PUB/FINGERPRINTS")
    DEVCRT="$DEVDIR/mkosi.crt"
    DEVRING="$DEVDIR/mkosi.extra/usr/lib/systemd/import-pubring.gpg"
    DEVML="$DEVDIR/mkosi.extra/usr/lib/ferrix/mldsa.d/ferrix.pem"
    cd "$DIR"
    [ -f SHA256SUMS ] && [ -f SHA256SUMS.gpg ] && [ -f SHA256SUMS.mldsa ] || { echo "  REFUSED: $DIR lacks SHA256SUMS or a signature" >&2; exit 1; }
    # The list names exactly the files there, and each one's sum matches
    diff <(files) <(awk '{ sub(/^\*/, "", $2); print $2 }' SHA256SUMS | sort) > /dev/null || bad "SHA256SUMS doesn't list exactly the files in the folder"
    sha256sum --quiet -c SHA256SUMS || bad "a file doesn't match its SHA-256"
    # Both signatures, with the release keys (and not with the development ones)
    h=$(mktemp -d "$T/gnupg.XXXXXX")
    st=$(gpg --homedir "$h" --batch --no-default-keyring --keyring "$PUB/import-pubring.gpg" --trust-model always \
             --status-fd 1 --verify SHA256SUMS.gpg SHA256SUMS 2> /dev/null || true)
    printf '%s\n' "$st" | grep -q "^\[GNUPG:\] VALIDSIG $gpgfpr " && echo "  SHA256SUMS.gpg: good, release key $gpgfpr" || bad "SHA256SUMS.gpg isn't signed with the release update key"
    if [ -f "$DEVRING" ] && gpg --homedir "$h" --batch --no-default-keyring --keyring "$DEVRING" --trust-model always --verify SHA256SUMS.gpg SHA256SUMS > /dev/null 2>&1; then
        bad "SHA256SUMS.gpg is signed with the DEVELOPMENT update key"
    fi
    gpgconf --homedir "$h" --kill all 2> /dev/null || true
    if openssl pkeyutl -verify -pubin -inkey "$PUB/ferrix-mldsa.pem" -rawin -in SHA256SUMS -sigfile SHA256SUMS.mldsa -pkeyopt context-string:ferrix-updates > /dev/null 2>&1; then
        echo "  SHA256SUMS.mldsa: good, release ML-DSA-65 key"
    else bad "SHA256SUMS.mldsa isn't signed with the release ML-DSA key"; fi
    if [ -f "$DEVML" ] && openssl pkeyutl -verify -pubin -inkey "$DEVML" -rawin -in SHA256SUMS -sigfile SHA256SUMS.mldsa -pkeyopt context-string:ferrix-updates > /dev/null 2>&1; then
        bad "SHA256SUMS.mldsa is signed with the DEVELOPMENT ML-DSA key"
    fi
    # PKCS#7 root hash signature in a verity-sig JSON, with the release certificate
    sigcheck() {   # JSONFILE WHAT  -> the root hash in SIGRH (not a subshell: bad() must count)
        local j rh fp
        j=$(tr -d '\0' < "$1")
        rh=$(printf '%s' "$j" | sed -n 's/.*"rootHash" *: *"\([0-9a-f]*\)".*/\1/p')
        fp=$(printf '%s' "$j" | sed -n 's/.*"certificateFingerprint" *: *"\([0-9a-f]*\)".*/\1/p')
        printf '%s' "$rh" > "$T/rh"
        printf '%s' "$j" | sed -n 's/.*"signature" *: *"\([A-Za-z0-9+\/=]*\)".*/\1/p' | base64 -d > "$T/rs" 2> /dev/null || true
        [ "$fp" = "$crtfpr" ] || { bad "$2: signed by certificate $fp, not the release one"; [ -f "$DEVCRT" ] && openssl smime -verify -binary -inform DER -in "$T/rs" -content "$T/rh" -nointern -certfile "$DEVCRT" -CAfile "$DEVCRT" -purpose any -out /dev/null > /dev/null 2>&1 && bad "$2 is signed with the DEVELOPMENT key"; }
        openssl smime -verify -binary -inform DER -in "$T/rs" -content "$T/rh" -nointern -certfile "$CRT" -CAfile "$CRT" -purpose any -out /dev/null > /dev/null 2>&1 \
            || bad "$2: its root hash signature doesn't verify with the release certificate"
        SIGRH=$rh
    }
    uuidfmt() { printf '%s' "$1" | tr 'a-f' 'A-F' | sed -E 's/(.{8})(.{4})(.{4})(.{4})(.{12})/\1-\2-\3-\4-\5/'; }
    for efi in $(ls ferrix_*.efi.xz 2> /dev/null); do
        v=${efi#ferrix_}; v=${v%.efi.xz}
        echo "  Ferrix $v:"
        [ -f "ferrix_$v.json" ] && python3 -I -c 'import json,sys; json.load(open(sys.argv[1]))' "ferrix_$v.json" || bad "$v: no ferrix_$v.json"
        want=$(python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1])).get("ukiSha256",""))' "ferrix_$v.json" 2> /dev/null || true)
        xz -dc "$efi" > "$T/uki"
        [ "$(sha256sum "$T/uki" | cut -d' ' -f1)" = "$want" ] && echo "    start file matches its ukiSha256" || bad "$v: the start file isn't the one ferrix_$v.json describes"
        sbverify --cert "$CRT" "$T/uki" > /dev/null 2>&1 && echo "    start file signed with the release Secure Boot key" || bad "$v: the start file isn't signed with the release key"
        [ -f "$DEVCRT" ] && sbverify --cert "$DEVCRT" "$T/uki" > /dev/null 2>&1 && bad "$v: the start file is signed with the DEVELOPMENT key"
        python3 -I - "$T/uki" "$T" <<'PY'
import pefile, sys
pe = pefile.PE(sys.argv[1])
for s in pe.sections:
    n = s.Name.rstrip(b"\0").decode()
    if n in (".pcrpkey", ".cmdline"):
        open(sys.argv[2] + "/u" + n, "wb").write(s.get_data()[:s.Misc_VirtualSize])
PY
        cmp -s <(tr -d '\0' < "$T/u.pcrpkey") "$PUB/tpm2-pcr-public-key.pem" && echo "    its PCR key is the release one" || bad "$v: the start file's PCR key isn't the release one"
        usrhash=$(tr -d '\0' < "$T/u.cmdline" | tr ' ' '\n' | sed -n 's/^usrhash=//p')
        set -- ferrix_"$v".usr-"$ARCH"-verity-sig.*.raw.xz
        if [ -f "$1" ]; then
            xz -dc "$1" > "$T/sig.json"
            sigcheck "$T/sig.json" "$v's /usr"; rh=$SIGRH
            [ "$rh" = "$usrhash" ] && echo "    /usr's verity signature: release key, over the start file's usrhash" || bad "$v: /usr's signed root hash isn't the start file's usrhash"
            # (mkosi names them by the partition UUID, the root hash's halves, without dashes)
            ls | grep -qix -e "ferrix_$v.usr-$ARCH.${rh:0:32}.raw.xz" -e "ferrix_$v.usr-$ARCH.$(uuidfmt "${rh:0:32}").raw.xz" \
                && ls | grep -qix -e "ferrix_$v.usr-$ARCH-verity.${rh:32:32}.raw.xz" -e "ferrix_$v.usr-$ARCH-verity.$(uuidfmt "${rh:32:32}").raw.xz" \
                && echo "    /usr and its hashes carry that root hash" || bad "$v: the /usr files aren't the ones the root hash names"
        else bad "$v: no /usr verity signature file for $ARCH"; fi
        rm -f "$T/uki"
    done
    for ax in $(ls addon-*.raw.xz 2> /dev/null); do
        base=${ax%.raw.xz}
        echo "  ${base#addon-}:"
        [ -f "$base.json" ] && python3 -I -c 'import json,sys; json.load(open(sys.argv[1]))' "$base.json" || bad "$base: no $base.json"
        xz -dc "$ax" > "$T/addon.raw"
        python3 -I - "$T/addon.raw" "$T/addon-sig.json" <<'PY' || bad "$base: no signature partition"
import json, subprocess, sys
SIG = {"6db69de6-29f4-4758-a7a5-962190f00ce3", "41092b05-9fc8-4523-994f-2def0408b176",
       "c23ce4ff-44bd-4b00-b2d4-b41b3419e02a", "e7bb33fb-06cf-4e81-8273-e543b413e2e2"}
t = json.loads(subprocess.run(["sfdisk", "-J", sys.argv[1]], capture_output=True, check=True).stdout)["partitiontable"]
p = [p for p in t["partitions"] if p["type"].lower() in SIG]
if len(p) != 1:
    sys.exit(1)
with open(sys.argv[1], "rb") as f:
    f.seek(p[0]["start"] * t.get("sectorsize", 512))
    open(sys.argv[2], "wb").write(f.read(p[0]["size"] * t.get("sectorsize", 512)))
PY
        sigcheck "$T/addon-sig.json" "$base"; rh=$SIGRH
        ml=$(tr -d '\0' < "$T/addon-sig.json" | sed -n 's/.*"ferrixMlDsa65" *: *"\([A-Za-z0-9+\/=]*\)".*/\1/p')
        if [ -z "$ml" ]; then bad "$base has no ML-DSA signature"
        else
            printf '%s' "$ml" | base64 -d > "$T/ml" 2> /dev/null || true
            printf '%s' "$rh" > "$T/rh"
            if openssl pkeyutl -verify -pubin -inkey "$PUB/ferrix-mldsa.pem" -rawin -in "$T/rh" -sigfile "$T/ml" -pkeyopt context-string:ferrix-addon > /dev/null 2>&1; then
                echo "    signed: release Secure Boot key (PKCS#7) and release ML-DSA-65 key"
            else bad "$base: its ML-DSA signature isn't the release key's"; fi
        fi
        rm -f "$T/addon.raw"
    done
    [ $fail = 0 ] || { echo "REFUSED: $DIR doesn't check out" >&2; exit 1; }
    echo "  Everything in $(basename "$(dirname "$DIR")")/$(basename "$DIR") checks out."
    exit 0
fi

# ---------------------------------------------------------------------------
# On the Mac
# shellcheck source=release-lib.sh
. "$ROOT/scripts/release-lib.sh"
MODE=release
[ "${1:-}" = --test ] && { MODE=test; shift; }
CMD="${1:-}"
if [ "$MODE" = test ]; then PUBROOT="$ROOT/out/publish-test"; SUFFIX=-release-test; else PUBROOT="$ROOT/out/publish"; SUFFIX=-release; fi
DEVDIR="$ROOT/mkosi/mkosi.profiles/sealed"

# Check one channel folder in the VM (public keys only)
check_dir() {   # DIR ARCH PUBDIR
    limactl shell "$VM" -- bash "$ROOT/scripts/publish.sh" --in-vm check "$1" "$3" "$DEVDIR" "$2"
}

manifest() {
    local f="$PUBROOT/MANIFEST.txt" line ch d v
    {
        echo "Ferrix update folder ($([ "$MODE" = test ] && echo "TEST RELEASE, never upload" || echo release)), made by scripts/publish.sh on $(date -u '+%Y-%m-%d %H:%M UTC')."
        echo "Upload this whole folder as it is (scripts/publish.sh how)."
        for line in "$PUBROOT"/*/.line; do
            [ -f "$line" ] || continue
            d=$(dirname "$line")
            echo
            echo "$(basename "$d"): $(sed -n 's/^TARGET=//p' "$line"), served at $(fx_channel_url "$(sed -n 's/^BASEURL=//p' "$line")" '<channel>')"
            echo "  keys: Secure Boot $(sed -n 's/^SECUREBOOT_SHA256=//p' "$line")"
            echo "        chip PCR $(sed -n 's/^PCR_SHA256=//p' "$line")"
            echo "        updates GnuPG $(sed -n 's/^GPG_FPR=//p' "$line")"
            echo "        ML-DSA-65 $(sed -n 's/^MLDSA_SHA256=//p' "$line")"
            for ch in "$d"/*/; do
                ch=${ch%/}
                [ -f "$ch/SHA256SUMS" ] || continue
                echo "  channel $(basename "$ch"): SHA256SUMS $(shasum -a 256 "$ch/SHA256SUMS" | cut -d' ' -f1)"
                for v in $(cd "$ch" && ls ferrix_*.efi.xz 2> /dev/null | sed 's/^ferrix_//; s/\.efi\.xz$//' | sort -V); do
                    echo "    Ferrix $v: $(du -ch "$ch"/ferrix_"$v".* | tail -n 1 | cut -f1), $(python3 -I -c 'import json,sys,time; j=json.load(open(sys.argv[1])); print(("security fix, " if j.get("security") else "") + "built " + time.strftime("%Y-%m-%d %H:%M", time.gmtime(j.get("built", 0))))' "$ch/ferrix_$v.json")"
                    for a in "$ch"/addon-*_"$v".raw.xz; do
                        [ -f "$a" ] || continue
                        a=$(basename "$a" .raw.xz); a=${a#addon-}
                        echo "      add-on ${a%_"$v"}: $(du -h "$ch/addon-$a.raw.xz" | cut -f1)"
                    done
                done
            done
        done
    } > "$f"
    echo "Wrote ${f#"$ROOT"/}"
}

# The gh commands for each published channel whose address is a GitHub
# release (BASEURL in <arch>/.line); printed, never run
how_github() {
    local line d ch url repo tag dir found=no
    for line in "$PUBROOT"/*/.line; do
        [ -f "$line" ] || continue
        d=$(dirname "$line")
        for ch in "$d"/*/; do
            ch=${ch%/}
            [ -f "$ch/SHA256SUMS" ] || continue
            url=$(fx_channel_url "$(sed -n 's/^BASEURL=//p' "$line")" "$(basename "$ch")")
            if [[ ! "$url" =~ ^https://github\.com/([^/]+/[^/]+)/releases/download/([^/]+)/$ ]]; then
                echo "# $(basename "$d")/$(basename "$ch"): $url isn't a GitHub release address (scripts/publish.sh how)"
                continue
            fi
            repo=${BASH_REMATCH[1]}; tag=${BASH_REMATCH[2]}; dir=${ch#"$ROOT"/}
            found=yes
            cat <<EOF
# ---- $(basename "$d") $(basename "$ch") -> $url
# Once (gh auth login first): the release. Its tag is made on the repository's
# default branch, so the repository needs one commit. Not a draft (a draft's
# files can't be downloaded) and not "latest".
gh release create $tag --repo $repo --title "Ferrix $(basename "$d") $(basename "$ch")" --notes "Ferrix updates for $(basename "$d"), channel $(basename "$ch"). Installed computers download from here." --latest=false

# Each time after scripts/publish.sh add/withdraw, from the folder:
cd $dir
have=\$(gh release view $tag --repo $repo --json assets --jq '.assets[].name')
# 1. New files: their names carry their version, so they never change; only what isn't there yet
for f in ferrix_* addon-*; do printf '%s\n' "\$have" | grep -qxF "\$f" || gh release upload $tag "\$f" --repo $repo; done
# 2. The two signatures, then SHA256SUMS last (--clobber replaces them; a check in that
#    minute fails and the next one takes the new list)
gh release upload $tag SHA256SUMS.gpg SHA256SUMS.mldsa --repo $repo --clobber
gh release upload $tag SHA256SUMS --repo $repo --clobber
# 3. Files the new list no longer names (a withdrawn version), after it
for f in \$have; do case "\$f" in SHA256SUMS*) continue ;; esac; [ -e "\$f" ] || gh release delete-asset $tag "\$f" --repo $repo --yes; done
# 4. Check: GitHub serves the new list (it answers with a redirect to its file servers)
curl -fsSL ${url}SHA256SUMS | diff - SHA256SUMS && echo "$tag serves this SHA256SUMS"
cd - > /dev/null

EOF
        done
    done
    if [ $found = no ]; then
        cat <<'EOF'
Nothing published for a GitHub release yet. Build with
  FERRIX_UPDATE_URL=https://github.com/OWNER/REPO/releases/download/{arch}-{channel}
then scripts/publish.sh add …; this prints the gh commands for each channel
(release <arch>-<channel> of OWNER/REPO).
EOF
    fi
}

how() {
    cat <<EOF
How to upload ${PUBROOT#"$ROOT"/}/ (nothing here uploads it). The images look for
FERRIX_UPDATE_URL/<arch>/<channel>/, so FERRIX_UPDATE_URL must be the address of this
folder's top on the host. Any static host works (plain files over https;
SHA256SUMS changes on every publish, so it must not be cached for long):

- A VPS or any web server (nginx, Caddy, Apache), in two passes so a computer
  never sees a SHA256SUMS that names a file not there yet:
    rsync -av --exclude 'SHA256SUMS*' ${PUBROOT#"$ROOT"/}/ user@host:/var/www/ferrix-updates/
    rsync -av --delete-after ${PUBROOT#"$ROOT"/}/ user@host:/var/www/ferrix-updates/
- Object storage (S3, Cloudflare R2, Backblaze B2) with its own CLI, e.g.:
    aws s3 sync ${PUBROOT#"$ROOT"/}/ s3://BUCKET/ --delete --cache-control max-age=300
  then upload each channel's SHA256SUMS, SHA256SUMS.gpg and SHA256SUMS.mldsa once more,
  last, so they never name a file that isn't there yet.
- GitHub releases: one release per architecture and channel, its assets the
  channel folder's files (build with
  FERRIX_UPDATE_URL=https://github.com/OWNER/REPO/releases/download/{arch}-{channel});
  the exact commands: scripts/publish.sh how github. Assets up to 2 GB each;
  /usr is about 0.8 GB compressed.

After uploading, check it from anywhere:
    curl -fsSI FERRIX_UPDATE_URL/<arch>/stable/SHA256SUMS
EOF
}

case "$CMD" in
add|withdraw)
    T="${2:-}"; V="${3:-}"; CH="${4:-stable}"
    [ -n "$T" ] && [ -n "$V" ] || { sed -n '2,32p' "$0" >&2; exit 1; }
    [[ "$V" =~ ^[0-9]+(\.[0-9]+)*$ ]] || fx_die "Version: digits and dots, like 1.0.0"
    case "$CH" in stable|beta) ;; *) fx_die "Channel: stable or beta" ;; esac
    if [ "$CMD" = add ]; then
        case "$T" in arm64|x86-64) T="$T-sealed" ;; esac
        S="$ROOT/out/$T$SUFFIX/updates/$V"
        INFO="$S/.release-info"
        [ -f "$INFO" ] || fx_die "No release build $V: out/$T$SUFFIX/updates/$V/.release-info (scripts/build.sh … $V --release$([ "$MODE" = test ] && echo -test))"
        kind=$(sed -n 's/^KIND=//p' "$INFO")
        [ "$kind" = "${SUFFIX#-}" ] || fx_die "out/$T$SUFFIX/updates/$V was built as $kind"
        ARCH=$(sed -n 's/^ARCH=//p' "$INFO")
        KEYKIND=$(sed -n 's/^KEYS=//p' "$INFO")
        [ "$MODE" = test ] || [ "$KEYKIND" = release ] || fx_die "$V was signed with $KEYKIND keys; a real channel takes release keys only"
    else
        ARCH="$T"
        case "$ARCH" in arm64|x86-64) ;; *) fx_die "withdraw ARCH VERSION [CHANNEL]: ARCH is arm64 or x86-64" ;; esac
        [ -f "$PUBROOT/$ARCH/.line" ] || fx_die "Nothing published for $ARCH in ${PUBROOT#"$ROOT"/}"
        KEYKIND=$(sed -n 's/^KEYS=//p' "$PUBROOT/$ARCH/.line")
        INFO="$PUBROOT/$ARCH/.line"
    fi
    KEYDIR=$(fx_keydir "$KEYKIND") || fx_die "Open the key image these were signed with: scripts/release-keys.sh$([ "$KEYKIND" = test ] && echo " --test") mount"
    PUBDIR=$(fx_pubdir "$KEYKIND")
    fx_check_keys "$KEYDIR" "$PUBDIR"
    for k in SECUREBOOT_SHA256 PCR_SHA256 GPG_FPR MLDSA_SHA256; do
        [ "$(fx_fpr "$INFO" "$k")" = "$(fx_fpr "$KEYDIR/FINGERPRINTS" "$k")" ] || fx_die "$V was built with other keys than the open key image's ($k)"
    done
    LINE="$PUBROOT/$ARCH/.line"
    if [ "$CMD" = add ] && [ -f "$LINE" ]; then
        # One target per architecture, one address, one set of keys
        for k in TARGET BASEURL KEYS SECUREBOOT_SHA256 PCR_SHA256 GPG_FPR MLDSA_SHA256; do
            [ "$(fx_fpr "$LINE" "$k")" = "$(fx_fpr "$INFO" "$k")" ] || fx_die "${PUBROOT#"$ROOT"/}/$ARCH holds $(fx_fpr "$LINE" TARGET) builds for $(fx_fpr "$LINE" BASEURL); $V differs in $k"
        done
    fi
    C="$PUBROOT/$ARCH/$CH"
    NEW="$PUBROOT/$ARCH/.$CH.new"
    rm -rf "$NEW"; mkdir -p "$NEW"
    # The channel as it is (APFS clones: no space), less this version, plus
    # this version's files when adding
    if [ -d "$C" ]; then
        for f in "$C"/ferrix_* "$C"/addon-*; do
            [ -f "$f" ] || continue
            case "$(basename "$f")" in ferrix_"$V".*|addon-*_"$V".*) continue ;; esac
            cp -c "$f" "$NEW/" 2> /dev/null || cp "$f" "$NEW/"
        done
    fi
    if [ "$CMD" = add ]; then
        n=0
        for f in "$S"/ferrix_"$V".* "$S"/addon-*_"$V".*; do
            [ -f "$f" ] || continue
            cp -c "$f" "$NEW/" 2> /dev/null || cp "$f" "$NEW/"
            n=$((n + 1))
        done
        [ "$n" -ge 5 ] || { rm -rf "$NEW"; fx_die "out/$T$SUFFIX/updates/$V is incomplete ($n files)"; }
    fi
    # Sign with the release keys (in the VM's memory for this, then gone),
    # then check everything in it
    VMKEYS=$(fx_vm_load "$KEYDIR")
    trap 'fx_vm_unload "$VMKEYS"; rm -rf "$NEW"' EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM
    limactl shell "$VM" -- sudo bash "$ROOT/scripts/publish.sh" --in-vm sign "$NEW" "$PUBDIR" "$DEVDIR" "$ARCH" "$VMKEYS"
    fx_vm_unload "$VMKEYS"; VMKEYS=""
    echo "Checking ${NEW#"$ROOT"/}:"
    check_dir "$NEW" "$ARCH" "$PUBDIR" || fx_die "Not published: the folder didn't check out (above)."
    # In place: the new folder for the old
    if [ -d "$C" ]; then mv "$C" "$C.old"; fi
    mv "$NEW" "$C"
    rm -rf "$C.old"
    trap - EXIT
    if [ "$CMD" = add ]; then
        grep -E '^(TARGET|ARCH|BASEURL|KEYS|SECUREBOOT_SHA256|PCR_SHA256|GPG_FPR|MLDSA_SHA256)=' "$INFO" > "$LINE"
    fi
    echo "$ARCH/$CH now offers: $(cd "$C" && ls ferrix_*.efi.xz 2> /dev/null | sed 's/^ferrix_//; s/\.efi\.xz$//' | sort -V | paste -sd' ' -)"
    manifest
    echo
    how
    ;;
check)
    [ -d "$PUBROOT" ] || fx_die "Nothing in ${PUBROOT#"$ROOT"/} yet"
    rc=0
    for line in "$PUBROOT"/*/.line; do
        [ -f "$line" ] || continue
        d=$(dirname "$line")
        PUBDIR=$(fx_pubdir "$(sed -n 's/^KEYS=//p' "$line")")
        for ch in "$d"/*/; do
            ch=${ch%/}
            echo "$(basename "$d")/$(basename "$ch"):"
            check_dir "$ch" "$(sed -n 's/^ARCH=//p' "$line")" "$PUBDIR" || rc=1
        done
    done
    exit $rc
    ;;
serve)
    PORT="${2:-8431}"
    [[ "$PORT" =~ ^[0-9]+$ ]] || fx_die "PORT: a number"
    [ -d "$PUBROOT" ] || fx_die "Nothing in ${PUBROOT#"$ROOT"/} yet"
    echo "Serving ${PUBROOT#"$ROOT"/}/ on http://127.0.0.1:$PORT/ (QEMU: http://10.0.2.2:$PORT/); Ctrl-C stops it."
    exec python3 -m http.server "$PORT" --bind 127.0.0.1 --directory "$PUBROOT"
    ;;
how) if [ "${2:-}" = github ]; then how_github; else how; fi ;;
*) sed -n '2,32p' "$0" >&2; exit 1 ;;
esac
