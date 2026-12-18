#!/usr/bin/env python3
"""Has Debian published anything the released Ferrix doesn't have yet?

Installed Ferrix has no apt: a Debian fix reaches people only with the next
Ferrix version. This compares the packages in the newest version in out/publish
(both chips, its add-ons too) with Debian 13 as it is now, and lists what's
missing, security fixes first, then the parts whose version is set by hand.

  scripts/debian-check.py [VERSION]   the check (make debian-check); VERSION: a
                                      release build that isn't published yet
  scripts/debian-check.py --daily     the same, quietly: a Mac notification only
                                      when something matters (see daily())
  scripts/debian-check.py --daily-on  run --daily every morning (a LaunchAgent)
  scripts/debian-check.py --off       stop that

Where things come from:
- What Ferrix has: the package database inside the release's image, read once
  in the build VM and kept in out/debian-check/packages/, so later checks need
  neither the VM nor the image. Add-ons: the list scripts/build-addon.sh leaves
  in out/<target>/packages/.
- What Debian has: the package lists of trixie, trixie-updates, trixie-security
  and trixie-backports, over https, each checked against the SHA-256 in its
  InRelease file. (This Mac has no gpgv, so InRelease's own signature isn't
  checked here. Nothing is installed from this; image builds check it.)
- Which security advisory (DSA) a fix belongs to: the Debian security team's
  list. A DSA counts even when the package lists don't show it, and the other
  way round.
Nothing about this computer or Ferrix is sent: it only fetches public files.
"""
import concurrent.futures as cf
import datetime as dt
import functools
import gzip
import hashlib
import http.client
import json
import lzma
import os
import plistlib
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.request
from email.utils import parsedate_to_datetime
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WORK = Path(os.environ.get("FERRIX_DEBIAN_CHECK_DIR", ROOT / "out/debian-check"))
VM = "ferrix-build"
ARCHES = {"arm64": "arm64", "x86-64": "amd64"}   # Ferrix's name: Debian's
DEBIAN = "https://deb.debian.org/debian"
SECURITY = "https://deb.debian.org/debian-security"
SUITES = {"trixie": DEBIAN, "trixie-updates": DEBIAN, "trixie-security": SECURITY, "trixie-backports": DEBIAN}
# The image takes main and non-free-firmware; add-ons contrib and non-free too
COMPONENTS = ("main", "contrib", "non-free", "non-free-firmware")
DSA_LIST = "https://salsa.debian.org/security-tracker-team/security-tracker/-/raw/master/data/DSA/list"

# A fix in one of these shouldn't wait for the weekly version: they face the
# network, guard the system, or open files that come from strangers
# (docs/design.md: "emergency rebuilds within about a day"). Source packages.
URGENT = {
    "the kernel": "linux",
    "the browser": "firefox-esr",
    "encryption and secure connections": "openssl gnutls28 nss libsodium libgcrypt20 p11-kit ca-certificates",
    "the base system": "systemd glibc dbus polkit-1 pam shadow util-linux sudo greetd shim shim-signed",
    "Wi-Fi, Bluetooth and the network": "iwd wpa bluez curl nghttp2 libssh libssh2 openssh avahi nftables wireguard-tools",
    "opens files from others": "poppler mupdf qpdf libarchive ffmpeg mpv libraw exiv2 tiff libwebp libjxl libheif "
                               "libpng1.6 libjpeg-turbo giflib librsvg freetype harfbuzz fontconfig tesseract taglib "
                               "libvpx dav1d aom opus flac libreoffice xz-utils zlib bzip2 unrar-nonfree clamav expat libxml2",
    "printing": "cups cups-filters",
    "walls between apps": "flatpak bubblewrap xdg-dbus-proxy xdg-desktop-portal podman crun runc apparmor qemu",
}
URGENT = {src: why for why, names in URGENT.items() for src in names.split()}

# Ferrix's own rebuilds of a Debian package: Debian's newer one wins in the next
# image by itself, but it's the fat or Evolution-linked original until rebuilt
REBUILT = {"mupdf": "pkg-mupdf", "bluez": "pkg-obexd"}


class Trouble(Exception):
    """Something the person has to know or do; shown as it is."""


# ---------- Debian's version numbers ----------

def _order(c):
    return -1 if c == "~" else 0 if c == "" else ord(c) if c.isalpha() else ord(c) + 256


def _compare_part(a, b):
    """dpkg's verrevcmp: text and numbers in turn; ~ sorts before everything."""
    i = j = 0
    while i < len(a) or j < len(b):
        while (i < len(a) and not a[i].isdigit()) or (j < len(b) and not b[j].isdigit()):
            x = _order(a[i]) if i < len(a) and not a[i].isdigit() else 0
            y = _order(b[j]) if j < len(b) and not b[j].isdigit() else 0
            if x != y:
                return -1 if x < y else 1
            i += 1
            j += 1
        m, n = i, j
        while i < len(a) and a[i].isdigit():
            i += 1
        while j < len(b) and b[j].isdigit():
            j += 1
        x, y = int(a[m:i] or 0), int(b[n:j] or 0)
        if x != y:
            return -1 if x < y else 1
    return 0


def compare(a, b):
    def split(v):
        epoch, colon, rest = v.partition(":")
        if not colon:
            epoch, rest = "0", v
        upstream, dash, revision = rest.rpartition("-")
        return (int(epoch), upstream, revision) if dash else (int(epoch), rest, "")
    (ea, ua, ra), (eb, ub, rb) = split(a), split(b)
    if ea != eb:
        return -1 if ea < eb else 1
    return _compare_part(ua, ub) or _compare_part(ra, rb)


newest = functools.partial(max, key=functools.cmp_to_key(compare))


# ---------- fetching ----------

TRICKLE = (20, 25_000)   # fewer bytes a second than this, for this many seconds: try another connection
LONGEST = 600            # the last try goes on however slow it is (a slow line), but no longer than this


def body(r, last):
    """What a server sends, unless it slows to a trickle: a timeout only counts silence."""
    data, start = bytearray(), time.monotonic()
    since, had = start, 0
    while piece := r.read1(1 << 16):
        data += piece
        now = time.monotonic()
        if last and now - start > LONGEST:
            raise TimeoutError(f"still not all here after {LONGEST // 60} minutes")
        if now - since >= TRICKLE[0]:
            if not last and len(data) - had < TRICKLE[1] * (now - since):
                raise TimeoutError("the download slowed to a trickle")
            since, had = now, len(data)
    if r.length:   # (read1 doesn't say so itself when it was cut off)
        raise http.client.IncompleteRead(bytes(data), r.length)
    return bytes(data)


def fetch(url, timeout=45, keep=None):
    """A file from the web. keep: a name to keep it by, then it's only fetched
    again when the server says it changed."""
    kept, tag = WORK / "lists" / f"{keep}", WORK / "lists" / f"{keep}.etag"
    headers = {"Accept-Encoding": "gzip"} if keep else {}
    if keep and kept.exists() and tag.exists():
        headers["If-None-Match"] = tag.read_text()
    for attempt in (1, 2, 3):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=timeout) as r:
                data = body(r, last=attempt == 3)
                if r.headers.get("Content-Encoding") == "gzip":
                    data = gzip.decompress(data)
                if keep and r.headers.get("ETag"):
                    write(kept, data)
                    write(tag, r.headers["ETag"])
                return data
        except (OSError, http.client.HTTPException) as e:   # (cut off halfway is the second kind)
            if getattr(e, "code", None) == 304:
                os.utime(kept)   # (it's as good as new)
                return kept.read_bytes()
            error = e
            if getattr(e, "code", 500) < 500:   # (not found won't change by asking again)
                break
            time.sleep(attempt)
    raise Trouble(f"Couldn't get {url}: {error}")


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    # (its own name in each thread: two chips' lists can be the same file)
    tmp = path.with_name(f"{path.name}.{os.getpid()}-{threading.get_ident()}.tmp")
    tmp.write_bytes(data if isinstance(data, bytes) else data.encode())
    tmp.replace(path)


def stanzas(text):
    """(name, version, source, source version) of each package in a Packages file."""
    for block in text.split("\n\n"):
        f = dict(re.findall(r"^(Package|Version|Source): (.+)$", block, re.M))
        if "Package" in f and "Version" in f:
            yield f["Package"], f["Version"], *source_of(f["Package"], f["Version"], f.get("Source", ""))


def source_of(name, version, source):
    src, _, srcver = source.partition(" (")
    src, srcver = src or name, srcver.rstrip(")") or version
    # The signed kernel (linux-signed-arm64, 6.12.122+1) is the kernel (linux, 6.12.122-1)
    if src.startswith("linux-signed-"):
        src, srcver = "linux", version
    return src, srcver


def package_list(suite, part, sha256):
    """One Packages file as {name: [version, source, source version]}, kept by its checksum."""
    kept = WORK / "lists" / f"{sha256}.json"
    if kept.exists():
        kept.touch()
        return json.loads(kept.read_text())
    folder = part.rpartition("/")[0]
    raw = fetch(f"{SUITES[suite]}/dists/{suite}/{folder}/by-hash/SHA256/{sha256}", 120)
    if hashlib.sha256(raw).hexdigest() != sha256:
        raise Trouble(f"Debian's {suite} {part} doesn't match its checksum. Try again later.")
    found = {}
    for name, version, src, srcver in stanzas(lzma.decompress(raw).decode()):
        if name not in found or compare(version, found[name][0]) > 0:
            found[name] = [version, src, srcver]
    write(kept, json.dumps(found))
    return found


def debian_now(pool):
    """{Debian arch: {suite: {package: [version, source, source version]}}} and each suite's date."""
    releases = dict(zip(SUITES, pool.map(lambda s: fetch(f"{SUITES[s]}/dists/{s}/InRelease").decode(), SUITES)))
    jobs, dates = {}, {}
    for suite, text in releases.items():
        head = dict(re.findall(r"^([A-Z][A-Za-z-]+): (.+)$", text, re.M))
        if head.get("Codename") != suite:
            raise Trouble(f"Debian's {suite} list says it's {head.get('Codename')}.")
        dates[suite] = parsedate_to_datetime(head["Date"])
        until = head.get("Valid-Until")
        if until and parsedate_to_datetime(until) < dt.datetime.now(dt.timezone.utc):
            raise Trouble(f"Debian's {suite} list is out of date (it was good until {until}).")
        sums = {p: h for h, p in re.findall(r"^ ([0-9a-f]{64}) +\d+ (\S+)$", text, re.M)}
        for arch in ARCHES.values():
            for comp in COMPONENTS:
                part = f"{comp}/binary-{arch}/Packages.xz"
                if part in sums:
                    jobs[suite, arch, comp] = pool.submit(package_list, suite, part, sums[part])
            if (suite, arch, "main") not in jobs:
                raise Trouble(f"Debian's {suite} has no package list for {arch}.")
    now = {arch: {suite: {} for suite in SUITES} for arch in ARCHES.values()}
    for (suite, arch, _), job in jobs.items():
        now[arch][suite].update(job.result())
    # Lists not used for a month go
    for old in (WORK / "lists").glob("*.json"):
        if old.stat().st_mtime < time.time() - 30 * 86400:
            old.unlink()
    return now, dates


def advisories():
    """{source: [(fixed version, DSA, date, number of CVEs)]} for trixie, and a
    note when that isn't today's list. Its server is slow and sometimes cuts
    off; security fixes are found from the package lists too, so an older list
    (or none) only leaves out names and links."""
    found, dsa, note, kept = {}, None, "", WORK / "lists/DSA-list"
    try:
        # (one from the last three hours will do: running this twice is quick)
        recent = kept.exists() and time.time() - kept.stat().st_mtime < 3 * 3600
        text = kept.read_text() if recent else fetch(DSA_LIST, 30, keep=kept.name).decode()
    except Trouble:
        if not kept.exists():
            return {}, "Debian's list of security advisories couldn't be fetched, so fixes are shown without their numbers."
        text = kept.read_text()
        note = f"Debian's list of security advisories couldn't be fetched; this uses the one from {date(dt.datetime.fromtimestamp(kept.stat().st_mtime).astimezone().isoformat())}."
    for line in text.splitlines():
        if m := re.match(r"\[(\d+ \w+ \d+)\] (DSA-\S+) ", line):
            dsa = [m[2], m[1], 0]
        elif dsa and line.startswith("\t{"):
            dsa[2] = len(re.findall(r"CVE-", line))
        elif dsa and (m := re.match(r"\t\[trixie\] - (\S+) (\d\S*)", line)):
            found.setdefault(m[1], []).append((m[2], *dsa))
    if not found:
        raise Trouble("Debian's list of security advisories came back empty.")
    return found, note


# ---------- what Ferrix has ----------

def release(version):
    """[(arch, target, version)] to check: the newest in out/publish, or this VERSION's build."""
    out = []
    for arch in ARCHES:
        v = version
        if not v:
            names = (ROOT / "out/publish" / arch).glob("*/ferrix_*.json")
            versions = [m[1] for p in names if (m := re.fullmatch(r"ferrix_([\d.]+)\.json", p.name))]
            if not versions:
                continue
            v = newest(versions)
        for target in (f"{arch}-sealed-hardware-release", f"{arch}-sealed-release"):
            kept = WORK / "packages" / f"{target}_{v}.json"
            if (ROOT / "out" / target / f"ferrix_{v}.raw").exists() or kept.exists():
                out.append((arch, target, v))
                break
        else:
            if not version:
                raise Trouble(f"Ferrix {v} for {arch} is in out/publish, but its image isn't in out/ any more, "
                              "and what's in it was never noted down.")
    if not out:
        raise Trouble(f"No release build of Ferrix {version} in out/." if version else
                      "out/publish has no Ferrix version to check.")
    return out


# Reads the package database out of images, in the VM: read-only, one loop
# device each, which goes by itself when it's unmounted
READ_STATUS = r"""
set -euo pipefail
image=$1
m=$(mktemp -d /run/ferrix-debian-check.XXXXXX)
trap 'mountpoint -q "$m" && umount "$m"; rmdir "$m"' EXIT
read -r start size < <(sfdisk -J "$image" | python3 -I -c '
import json, sys
t = json.load(sys.stdin)["partitiontable"]
p = [p for p in t["partitions"] if p.get("name", "").startswith("ferrix_") and not p["name"].endswith(("_verity", "_verity_sig"))]
s = t.get("sectorsize", 512)
print(p[0]["start"] * s, p[0]["size"] * s)')
mount -t erofs -o "ro,loop,offset=$start,sizelimit=$size" "$image" "$m"
cat "$m/share/factory/var/lib/dpkg/status"
"""


def image_packages(target, version):
    """The image's packages, from out/debian-check/packages/ or, the first time, from the image."""
    kept = WORK / "packages" / f"{target}_{version}.json"
    image = ROOT / "out" / target / f"ferrix_{version}.raw"
    stamp = [image.stat().st_size, int(image.stat().st_mtime)] if image.exists() else None
    if kept.exists():
        data = json.loads(kept.read_text())
        if stamp in (None, data["image"]):   # (a version can be built again before it's published)
            return data["packages"]
    limactl = shutil.which("limactl")
    running = limactl and subprocess.run([limactl, "list", VM, "--format", "{{.Status}}"], capture_output=True, text=True).stdout.strip() == "Running"
    if not running:
        raise Trouble(f"What's in Ferrix {version} isn't noted down yet, and reading its image needs the build VM: "
                      "make vm-start, then make debian-check once.")
    r = subprocess.run([limactl, "shell", "--workdir", "/", VM, "--", "sudo", "bash", "-c", READ_STATUS, "read-status", str(image)],
                       capture_output=True, text=True, timeout=180)
    if r.returncode:
        raise Trouble(f"Couldn't read {image.relative_to(ROOT)} in the build VM: {r.stderr.strip()[-300:]}")
    packages = []
    for block in r.stdout.split("\n\n"):
        f = dict(re.findall(r"^(Package|Status|Version|Source|Depends|Pre-Depends): (.+)$", block, re.M))
        if f.get("Status", "").endswith(" installed"):
            src, srcver = source_of(f["Package"], f["Version"], f.get("Source", ""))
            needs = sorted(set(re.findall(r"(?:^|[,|])\s*([a-z0-9][a-z0-9.+-]+)", f.get("Depends", "") + "," + f.get("Pre-Depends", ""))))
            packages.append({"name": f["Package"], "version": f["Version"], "source": src, "source_version": srcver, "needs": needs})
    if len(packages) < 100:
        raise Trouble(f"{image.relative_to(ROOT)} seems to have only {len(packages)} packages, which can't be right.")
    write(kept, json.dumps({"image": stamp, "packages": packages}))
    return packages


def addon_packages(target, version):
    """{add-on: packages}, and the add-ons with Debian packages but no list of them."""
    lists, missing = {}, []
    for info in sorted((ROOT / "out" / target / "updates" / version).glob(f"addon-*_{version}.json")):
        name = info.name[len("addon-"):-len(f"_{version}.json")]
        conf = ROOT / "mkosi/addons" / name / "addon.conf"
        noted = ROOT / "out" / target / "packages" / f"addon-{name}_{version}.txt"
        if noted.exists():
            rows = [line.split() for line in noted.read_text().splitlines() if line and not line.startswith("#")]
            lists[name] = [{"name": n, "version": v, "needs": [], **dict(zip(("source", "source_version"), source_of(n, v, f"{s} ({sv})")))}
                           for n, v, s, sv in rows]
        # (dictionaries and languages only copy words out of packages)
        elif conf.exists() and re.search(r'^\s*(?:\w+\)\s*)?PACKAGES="[^"]', conf.read_text(), re.M):
            missing.append(name)
    return lists, missing


# ---------- comparing ----------

def missing_fixes(packages, lists, dsas):
    """What Debian has newer, by source: {source: {have, newest, packages, dsas, security}}."""
    found, elsewhere = {}, []
    for p in packages:
        if (p["name"].startswith("ferrix-") or "ferrix" in p["version"]) and p["source"] not in REBUILT:
            continue
        # Only what came from backports is compared with backports: apt never
        # takes anything else from there
        suites = [s for s in SUITES if s != "trixie-backports" or "~bpo" in p["version"]]
        offers = [(lists[s][p["name"]], s) for s in suites if p["name"] in lists[s]]
        if not offers:
            elsewhere.append(p["name"])
            continue
        best = newest(o[0] for o, _ in offers)
        security = any(s == "trixie-security" and compare(o[0], p["version"]) > 0 for o, s in offers)
        if compare(best, p["version"]) <= 0:
            continue
        srcver = next(o[2] for o, _ in offers if o[0] == best)
        row = found.setdefault(p["source"], {"have": p["source_version"], "newest": srcver, "packages": [], "dsas": [], "security": False})
        row["packages"].append(p["name"])
        row["newest"] = newest([row["newest"], srcver])
        row["security"] |= security
    for src in {p["source"] for p in packages}:
        have = min((p["source_version"] for p in packages if p["source"] == src), key=functools.cmp_to_key(compare))
        fixes = [d for d in dsas.get(src, []) if compare(d[0], have) > 0]
        if fixes:
            row = found.setdefault(src, {"have": have, "newest": newest(d[0] for d in fixes), "packages": sorted(p["name"] for p in packages if p["source"] == src), "dsas": [], "security": True})
            row["dsas"], row["security"] = fixes, True
    return found, elsewhere


def users_of(names, packages):
    """What else in the image needs these packages."""
    return sorted({p["name"] for p in packages if p["name"] not in names and set(p["needs"]) & set(names)})


# ---------- parts Debian doesn't update ----------

def pinned(path, pattern):
    m = re.search(pattern, (ROOT / path).read_text(), re.M)
    if not m:
        raise Trouble(f"no version found in {path}")
    return m[1]


def github(repo):
    """The newest release's tag, from where its page leads (the API allows only 60 questions an hour)."""
    page = f"https://github.com/{repo}/releases/latest"
    try:
        with urllib.request.urlopen(urllib.request.Request(page, method="HEAD"), timeout=45) as r:
            place, _, tag = r.url.rpartition("/tag/")
    except OSError as e:
        raise Trouble(f"Couldn't get {page}: {e}")
    if not place:
        raise Trouble(f"no release at {page}")
    return tag.lstrip("v")


def wine():
    base = "https://dl.winehq.org/wine/source/"
    top = max(int(n) for n in re.findall(r'href="(\d+)\.[0x]/"', fetch(base).decode()))
    versions = []
    for folder in (f"{top}.x/", f"{top}.0/", f"{top - 1}.x/"):   # (a new year's first folder holds only candidates)
        try:
            versions += re.findall(r'href="wine-(\d+\.\d+(?:\.\d+)?)\.tar\.xz"', fetch(base + folder).decode())
        except Trouble:
            pass
    return newest(versions)


def tailscale():
    return newest(re.findall(r"tailscale_([\d.]+)_arm64\.tgz", fetch("https://pkgs.tailscale.com/stable/?mode=json").decode()))


def llama():
    rows = fetch("https://api.ftp-master.debian.org/madison?package=llama.cpp&s=sid&a=source&text=on").decode()
    return newest(r.split("|")[1].strip() for r in rows.splitlines() if r.count("|") >= 2)


BY_HAND = [   # what, where its version is set, how to find it there, the newest there is
    ("Wine (Windows apps)", "mkosi/wine/sources.sh", r"^WINE_VERSION=(\S+)", wine),
    ("rclone (cloud drives)", "scripts/build-rclone.sh", r"^VERSION=(\S+)", lambda: github("rclone/rclone")),
    ("Rosenpass (VPN keys)", "scripts/build-rosenpass.sh", r"^VERSION=(\S+)", lambda: github("rosenpass/rosenpass")),
    ("xwayland-satellite (X11 apps)", "scripts/build-xwayland-satellite.sh", r"^VERSION=(\S+)", lambda: github("Supreeeme/xwayland-satellite")),
    ("Tailscale (add-on)", "mkosi/addons/tailscale/addon.conf", r'^PACKAGES="tailscale=([^"\s]+)"', tailscale),
    ("llama.cpp (the AI's engine)", "src/ai/CMakeLists.txt", r"/llama\.cpp_(\S+?)\.debian\.tar\.xz", llama),
]


def by_hand(row):
    what, path, pattern, latest = row
    try:
        return what, path, pinned(path, pattern), latest()
    except (Trouble, ValueError, KeyError) as e:
        return what, path, None, str(e)


# ---------- the check ----------

def check(version=None):
    with cf.ThreadPoolExecutor(16) as pool:
        targets = release(version)
        images = {t: pool.submit(image_packages, t[1], t[2]) for t in targets}
        hand = [pool.submit(by_hand, row) for row in BY_HAND]
        dsa_job = pool.submit(advisories)
        now, dates = debian_now(pool)
        dsas, dsa_note = dsa_job.result()
        result = {"versions": {a: v for a, _, v in targets}, "security_list": dates["trixie-security"].isoformat(),
                  "checked": dt.datetime.now().astimezone().isoformat(timespec="seconds"), "packages": {}, "fixes": {},
                  "unlisted": [], "elsewhere": [], "addons": [], "note": dsa_note, "by_hand": [h.result() for h in hand]}
        for target in targets:
            arch, folder, v = target
            image = images[target].result()
            addons, unlisted = addon_packages(folder, v)
            result["packages"][arch] = len(image)
            result["addons"] = sorted(set(result["addons"]) | set(addons))
            result["unlisted"] = sorted(set(result["unlisted"]) | set(unlisted))
            for place, packages in [("", image)] + sorted(addons.items()):
                found, elsewhere = missing_fixes(packages, now[ARCHES[arch]], dsas)
                result["elsewhere"] = sorted(set(result["elsewhere"]) | (set(elsewhere) - {"tailscale"}))
                for src, row in found.items():
                    f = result["fixes"].setdefault(f"{src} {row['have']}", {
                        "source": src, "have": row["have"], "newest": row["newest"], "security": False, "dsas": [],
                        "packages": [], "places": [], "chips": [], "users": [], "urgent": URGENT.get(src, "")})
                    f["newest"] = newest([f["newest"], row["newest"]])
                    f["security"] |= row["security"]
                    f["dsas"] = f["dsas"] or row["dsas"]
                    for key, new in (("packages", row["packages"]), ("places", [place]), ("chips", [arch]),
                                     ("users", users_of(row["packages"], image) if not place else [])):
                        f[key] = sorted(set(f[key]) | set(new))
    return result


def some(names, most=4):
    return ", ".join(names[:most]) + (f" and {len(names) - most} more" if len(names) > most else "")


def date(iso):
    d = dt.datetime.fromisoformat(iso).astimezone()
    return f"{d.day} {d:%b %H:%M}"


def report(r, colour=False):
    def paint(code, s):
        return f"\033[{code}m{s}\033[0m" if colour else s
    versions = sorted(set(r["versions"].values()))
    out = [f"Ferrix {' and '.join(versions)} ({' and '.join(r['versions'])}) against Debian 13, checked {date(r['checked'])}",
           f"Debian's security list is from {date(r['security_list'])}."]
    fixes = list(r["fixes"].values())
    groups = [("Security fixes to release soon", "1;31", [f for f in fixes if f["security"] and f["urgent"]]),
              ("Security fixes for the next version", "1;33", [f for f in fixes if f["security"] and not f["urgent"]]),
              ("Other updates", "1", [f for f in fixes if not f["security"]])]
    for title, code, rows in groups:
        if not rows:
            continue
        out += ["", paint(code, f"{title}: {len(rows)}")]
        for f in sorted(rows, key=lambda f: f["source"]):
            out.append(f"  {f['source']}  {f['have']} -> {f['newest']}" + (f"  ({f['urgent']})" if f["urgent"] else ""))
            for fixed, dsa, day, cves in f["dsas"][:3]:   # (newest first)
                out.append(f"      {dsa}, {day}" + (f", {cves} problem{'s' * (cves != 1)} fixed" if cves else "") + f": https://security-tracker.debian.org/tracker/{dsa}")
            if len(f["dsas"]) > 3:
                out.append(f"      and {len(f['dsas']) - 3} earlier, back to {f['dsas'][-1][2]}; {sum(d[3] for d in f['dsas'])} problems in all")
            where = ["the system" if not p else f"the {p} add-on" for p in f["places"]]
            chips = "" if len(f["chips"]) == len(r["versions"]) else f", {f['chips'][0]} only"
            out.append(f"      in {some(where)}{chips}: {some(f['packages'])}" + (f"; needed by {some(f['users'])}" if f["users"] else ""))
            if f["source"] in REBUILT:
                out.append(f"      Ferrix's own build of it: make {REBUILT[f['source']]} for each chip first")
    if not fixes:
        out += ["", paint("1;32", "Nothing is missing: every Debian package is the newest.")]
    else:
        out += ["", "The next image build takes these by itself; people get them when that version is published."]
    newer = [h for h in r["by_hand"] if h[2] and compare(h[3], h[2]) > 0]
    failed = [h for h in r["by_hand"] if not h[2]]
    out += ["", paint("1", "Set by hand (Debian doesn't update these)")]
    out += [f"  {what}  {have} -> {latest}   set in {path}" for what, path, have, latest in newer]
    current = [h[0].split(" (")[0] for h in r["by_hand"] if h[2] and h not in newer]
    if current:
        out.append(f"  Newest already: {', '.join(current)}")
    out += [f"  {what}: couldn't check ({why})" for what, _, _, why in failed]
    notes = [r["note"]] if r["note"] else []
    if r["unlisted"]:
        notes.append(f"Not checked, as these add-ons were built before their packages were noted down: {', '.join(r['unlisted'])}.")
    if r["elsewhere"]:
        notes.append(f"Not in Debian 13's lists: {some(r['elsewhere'], 8)}.")
    count = " / ".join(str(n) for n in r["packages"].values())
    out += [""] + notes + [f"Looked at {count} packages in the system" + (f", and the add-ons {', '.join(r['addons'])}." if r["addons"] else ".")]
    return "\n".join(out)


# ---------- every morning ----------

def notify(title, text):
    """A Mac notification. (The words go in as arguments, never into the script.)"""
    print(f"notification: {title}: {text}")
    if os.environ.get("FERRIX_DEBIAN_CHECK_QUIET"):
        return
    subprocess.run(["/usr/bin/osascript", "-e", "on run argv", "-e", "display notification (item 2 of argv) with title (item 1 of argv)",
                    "-e", "end run", title, text], check=False, timeout=30)


WEEK = 7 * 86400


def daily(now=None):
    """Says something only when it matters:
    - a fix to release soon: the day it's found, then weekly while it's missing;
    - other security fixes: together, once a week at most;
    - no check has worked for three days: once, then weekly.
    Ordinary updates and newer hand-set versions are only in the report."""
    now = now or time.time()
    kept = WORK / "daily.json"
    try:
        state = json.loads(kept.read_text())
    except (OSError, ValueError):
        state = {}
    told = state.setdefault("told", {})
    state.setdefault("worked", now)

    def due(key):
        return now - told.get(key, 0) >= WEEK - 3600   # (an hour's slack: "every morning" isn't exact)

    try:
        r = check()
    except Exception as e:   # whatever it was, silence would look like "all fine"
        print(f"{time.strftime('%F %T')} {type(e).__name__}: {e}")
        if now - state["worked"] >= 3 * 86400 - 3600 and due("trouble"):
            notify("Ferrix: Debian not checked", f"No check has worked since {time.strftime('%-d %b', time.localtime(state['worked']))}. Run make debian-check to see why.")
            told["trouble"] = now
        write(kept, json.dumps(state, indent=1))
        return 1
    state["worked"] = now
    told.pop("trouble", None)
    write(WORK / "report.txt", report(r) + "\n")
    security = [f for f in r["fixes"].values() if f["security"]]
    soon = {f"{f['source']} {f['newest']}": f["source"] for f in security if f["urgent"]}
    later = {f"{f['source']} {f['newest']}": f["source"] for f in security if not f["urgent"]}
    print(f"{time.strftime('%F %T')} checked: {len(soon)} to release soon, {len(later)} for the next version")
    version = newest(r["versions"].values())
    fresh = [k for k in soon if due(k)]
    if fresh:
        names = some(sorted({soon[k] for k in fresh}), 3)
        notify("Ferrix needs a new version soon", f"Debian fixed security problems in {names}. Ferrix {version} doesn't have this yet. Details: make debian-check")
    elif later and due("later"):
        names = some(sorted(set(later.values())), 3)
        notify("Security fixes for the next Ferrix", f"{names}: fixed in Debian, not yet in Ferrix {version}. Details: make debian-check")
        told["later"] = now
    told.update({k: now for k in fresh})
    # What's fixed by now is forgotten
    state["told"] = {k: t for k, t in told.items() if k in soon or k in ("later", "trouble")}
    write(kept, json.dumps(state, indent=1))
    return 0


LABEL = "org.ferrix.debian-check"
AGENT = Path.home() / "Library/LaunchAgents" / f"{LABEL}.plist"


def launchctl(*args):
    return subprocess.run(["/bin/launchctl", *args], capture_output=True, text=True)


def daily_on():
    WORK.mkdir(parents=True, exist_ok=True)
    tools = [str(Path(p).parent) for p in (shutil.which("limactl"), shutil.which("python3")) if p]
    write(AGENT, plistlib.dumps({
        "Label": LABEL,
        "ProgramArguments": [shutil.which("python3") or sys.executable, str(Path(__file__).resolve()), "--daily"],
        "EnvironmentVariables": {"PATH": ":".join(dict.fromkeys(tools + ["/usr/bin", "/bin", "/usr/sbin", "/sbin"]))},
        # A Mac asleep at 10 does it when it wakes
        "StartCalendarInterval": {"Hour": 10, "Minute": 0},
        "StandardOutPath": str(WORK / "daily.log"), "StandardErrorPath": str(WORK / "daily.log"),
        "ProcessType": "Background", "LowPriorityIO": True, "Nice": 10}))
    launchctl("bootout", f"gui/{os.getuid()}/{LABEL}")
    r = launchctl("bootstrap", f"gui/{os.getuid()}", str(AGENT))
    if r.returncode:
        raise Trouble(f"macOS didn't take the daily check: {r.stderr.strip()}")
    print("On: Debian is checked every day at 10:00 (or when the Mac next wakes). You hear about it only when it matters.\n"
          "Off again: make debian-check-off")


def daily_off():
    launchctl("bootout", f"gui/{os.getuid()}/{LABEL}")
    AGENT.unlink(missing_ok=True)
    print("Off: Debian isn't checked by itself any more. make debian-check still works.")


def main(args):
    if args == ["--daily"]:
        return daily()
    if args == ["--daily-on"]:
        return daily_on()
    if args == ["--off"]:
        return daily_off()
    if len(args) > 1 or (args and not re.fullmatch(r"\d+(\.\d+)*", args[0])):
        print(__doc__.split("Where things")[0].strip(), file=sys.stderr)
        return 2
    r = check(*args)
    if not args:
        write(WORK / "report.txt", report(r) + "\n")
    print(report(r, sys.stdout.isatty() and not os.environ.get("NO_COLOR")))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv[1:]))
    except Trouble as e:
        sys.exit(f"debian-check: {e}")
    except KeyboardInterrupt:
        sys.exit(130)
