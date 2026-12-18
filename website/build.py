#!/usr/bin/env python3
"""Ferrix's website (website/), put together into a folder to serve.

    python3 website/build.py [--out DIR] [--offline | --releases FILE]
                             [--repo OWNER/NAME] [--base-url URL] [--help-page]

The pages are website/*.html, site.css and site.js. This adds what they
show, from where it already lives in the repository, so nothing is kept
twice:
  - screenshots, look buttons and wallpapers from usb-maker/ui/look/ (as
    WebP, made smaller: needs cwebp and webpmux, Debian/Homebrew "webp");
  - the top's screenshot from website/pictures/ (a Windows program in its
    locker: Frosted by day, Glass at night; it's the link preview too);
  - the professor from branding/professor/ (moving, and a still for
    people who ask for less motion);
  - app icons from branding/icons/ (Frosted by day, Glass at night);
  - the logo from branding/ (flat, and steel on the lockers band);
  - fonts from usb-maker/ui/fonts/ and website/fonts/ (cut down to the
    letters the site uses, as WOFF2, when Python has fontTools and brotli;
    otherwise as they are);
  - the release key fingerprints from keys/release/FINGERPRINTS;
  - with --help-page only: help.html and help/, the page for a friend
    without Ferrix ("Get help from a friend", src/friend/CONTRACT.md). It's
    finished but isn't public yet: no other page links to it, and the
    published site is built without it;
  - the newest published Ferrix release, read from GitHub's API: its
    images (ferrix_VERSION_ARCH.json, .raw.zst or its parts), USB Maker's
    builds and the signed checksums. Drafts and pre-releases are never
    shown. --offline leaves it out (the page then says no release is out
    yet); --releases FILE reads the API's answer from a file instead.

The output goes to out/site/ by default. To look at it:
    python3 -m http.server -d out/site 8000
The GitHub workflow .github/workflows/website.yml runs this and publishes
the folder with GitHub Pages.
"""
import argparse, html, json, os, re, shutil, subprocess, sys, urllib.request
from datetime import datetime, timezone

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
LOOK = os.path.join(ROOT, "usb-maker/ui/look")
FONTS = os.path.join(ROOT, "usb-maker/ui/fonts")

# (source, name in img/, width or None to keep it)
PICTURES = [(f"{LOOK}/shot-{n}.jpg", f"shot-{n}.webp", None) for n in
            ("hello", "apps", "office", "weather", "files", "calendar", "lockers",
             "passwords", "online", "help", "pictures", "network", "whiteboard")]
PICTURES += [(f"{LOOK}/look-{n}.jpg", f"look-{n}.webp", None) for n in
             ("frosted", "glass", "gel", "unix", "gray", "mono")]
PICTURES += [(f"{HERE}/pictures/locker-{n}.jpg", f"locker-{n}.webp", None) for n in ("day", "night")]
PICTURES += [(f"{LOOK}/wall-frosted.jpg", "wall-frosted.webp", 1600),
             (f"{LOOK}/wall-glass.jpg", "wall-glass.webp", 1600)]
PROFESSOR = [("hello-ink.webp", "professor"), ("waiting-ink.webp", "professor-wait")]

# family, weight, file, unicode ranges kept
LATIN = "U+0000-024F,U+0259,U+02BB-02BC,U+02C6,U+02DA,U+02DC,U+0300-0301,U+0303,U+0309,U+0323,U+1E00-1EFF,U+2000-206F,U+20AC,U+2122,U+2190-2199,U+2212,U+2215,U+2713,U+FEFF"
FONT_LIST = [
    ("Inter", "400", f"{FONTS}/Inter-Regular.otf", LATIN),
    ("Inter", "500", f"{FONTS}/Inter-Medium.otf", LATIN),
    ("Inter", "600 700", f"{FONTS}/Inter-SemiBold.otf", LATIN),
    ("Sora", "600", f"{HERE}/fonts/Sora-SemiBold.otf", "U+0020-007E"),
    ("Pixelify Sans", "400 700", f"{FONTS}/PixelifySans-Variable.ttf", LATIN),
    ("JetBrains Mono", "400", f"{FONTS}/JetBrainsMono-Regular.ttf", "U+0020-007E,U+00A0-00FF,U+2014,U+2018-201D,U+2026"),
]
FONT_LICENCES = [f"{FONTS}/Inter-copyright.txt", f"{FONTS}/PixelifySans-OFL.txt",
                 f"{FONTS}/JetBrainsMono-copyright.txt", f"{HERE}/fonts/Sora-OFL.txt"]

USB_MAKER = re.compile(r"^Ferrix-USB-Maker-([0-9][0-9.]*)-(macos-universal|windows-x64|windows-arm64|linux-x86_64|linux-aarch64)(-setup)?\.(dmg|app\.zip|exe|AppImage|deb)$")
MAC = re.compile(r"^Ferrix-for-Mac-([0-9][0-9.]*)\.zip$")
IMAGE_JSON = re.compile(r"^ferrix_([0-9][0-9.]*)_(x86-64|arm64)\.json$")


def die(msg):
    sys.exit(f"build.py: {msg}")


def need(tool):
    path = shutil.which(tool)
    if not path:
        die(f"{tool} isn't installed (Debian: apt install webp; macOS: brew install webp)")
    return path


def run(*cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        die(f"{' '.join(cmd)} failed:\n{r.stderr.strip()}")


# ---- Pictures

def pictures(out):
    img = os.path.join(out, "img")
    os.makedirs(img, exist_ok=True)
    cwebp, webpmux = need("cwebp"), need("webpmux")
    for src, name, width in PICTURES:
        cmd = [cwebp, "-quiet", "-q", "80", "-m", "6", "-metadata", "none"]
        if width:
            cmd += ["-resize", str(width), "0"]
        run(*cmd, src, "-o", os.path.join(img, name))
    for src, name in PROFESSOR:
        path = os.path.join(ROOT, "branding/professor", src)
        shutil.copyfile(path, os.path.join(img, name + ".webp"))
        # The still: the drawing's first frame, for less motion
        run(webpmux, "-get", "frame", "1", path, "-o", os.path.join(img, name + "-still.webp"))
    shutil.copyfile(os.path.join(HERE, "pictures/locker-day.jpg"), os.path.join(img, "og.jpg"))
    shutil.copyfile(os.path.join(ROOT, "branding/ferrix-mark-flat.svg"), os.path.join(img, "mark.svg"))
    shutil.copyfile(os.path.join(ROOT, "branding/ferrix-mark-metal.svg"), os.path.join(img, "mark-metal.svg"))
    shutil.copyfile(os.path.join(ROOT, "branding/ferrix-mark-flat-small.svg"), os.path.join(out, "favicon.svg"))
    for look, name in (("frosted", "icons"), ("glass", "icons-night")):
        shutil.copytree(os.path.join(ROOT, "branding/icons", look), os.path.join(img, name), dirs_exist_ok=True)


# ---- Fonts

def fonts(out):
    dest = os.path.join(out, "fonts")
    os.makedirs(dest, exist_ok=True)
    try:
        from fontTools import subset
        import brotli  # noqa: F401 (WOFF2 needs it)
    except ImportError:
        subset = None
        print("build.py: no fontTools/brotli here, so the fonts go as they are (larger)", file=sys.stderr)
    css = ["/* Made by website/build.py. The fonts' licences are beside them. */"]
    for family, weight, src, ranges in FONT_LIST:
        base = os.path.splitext(os.path.basename(src))[0]
        if subset:
            name, fmt = base + ".woff2", "woff2"
            opts = subset.Options()
            opts.flavor = "woff2"
            opts.layout_features = ["kern", "liga", "calt", "ccmp", "locl", "mark", "mkmk", "tnum", "case"]
            opts.name_IDs = ["*"]
            f = subset.load_font(src, opts)
            s = subset.Subsetter(opts)
            s.populate(unicodes=subset.parse_unicodes(ranges))
            s.subset(f)
            subset.save_font(f, os.path.join(dest, name), opts)
        else:
            name = os.path.basename(src)
            fmt = "opentype" if src.endswith(".otf") else "truetype"
            shutil.copyfile(src, os.path.join(dest, name))
        css.append(f'@font-face {{ font-family: "{family}"; src: url(fonts/{name}) format("{fmt}"); '
                   f'font-weight: {weight}; font-display: swap; unicode-range: {ranges}; }}')
    for lic in FONT_LICENCES:
        shutil.copyfile(lic, os.path.join(dest, os.path.basename(lic)))
    with open(os.path.join(out, "fonts.css"), "w") as f:
        f.write("\n".join(css) + "\n")


# ---- The release

def get(url, token=None, as_json=True):
    req = urllib.request.Request(url, headers={"User-Agent": "ferrix-website-build",
                                               "Accept": "application/vnd.github+json" if as_json else "*/*"})
    if token and url.startswith("https://api.github.com/"):
        req.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(req, timeout=60) as r:
        body = r.read()
    return json.loads(body) if as_json else body


def release(repo, listing, token):
    """The newest published, finished-or-beta release that carries images,
    in the shape site.js reads; None when there's none."""
    best = None
    for r in listing:
        if r.get("draft") or r.get("prerelease") or not r.get("published_at"):
            continue
        if not any(IMAGE_JSON.match(a.get("name", "")) for a in r.get("assets", [])):
            continue
        if best is None or r["published_at"] > best["published_at"]:
            best = r
    if best is None:
        return None
    assets = {a["name"]: a for a in best["assets"] if a.get("state", "uploaded") == "uploaded"}
    url = lambda n: assets[n]["browser_download_url"]
    images, name, stage = [], None, None
    for n in sorted(assets):
        m = IMAGE_JSON.match(n)
        if not m:
            continue
        info = json.loads(get(url(n), as_json=False))
        if info.get("version") != m.group(1) or info.get("arch") != m.group(2):
            die(f"{n} in {best['tag_name']} names {info.get('version')} {info.get('arch')}")
        pieces = [p["name"] for p in info.get("parts") or []] or [info["zst"]["name"]]
        missing = [p for p in pieces if p not in assets]
        if missing:
            die(f"{best['tag_name']} lacks {', '.join(missing)}, which {n} names")
        images.append({"arch": info["arch"], "version": info["version"], "raw": info["raw"]["size"],
                       "files": [{"name": p, "size": assets[p]["size"], "url": url(p)} for p in pieces]})
        name, stage = name or info.get("name"), stage or info.get("stage")
    um, um_version = [], None
    for n in sorted(assets):
        m = USB_MAKER.match(n)
        if m:
            um_version = um_version or m.group(1)
            um.append({"system": m.group(2), "kind": "setup" if m.group(3) else m.group(4),
                       "name": n, "size": assets[n]["size"], "url": url(n)})
    # Ferrix for Mac (mac/scripts/build.sh --zip), when the release has it
    mac = None
    for n in sorted(assets):
        m = MAC.match(n)
        if m:
            mac = {"version": m.group(1), "name": n, "size": assets[n]["size"], "url": url(n)}
    return {
        "tag": best["tag_name"], "name": name or best.get("name") or best["tag_name"], "stage": stage,
        "published": best["published_at"], "url": best["html_url"], "images": images,
        "usbMaker": {"version": um_version, "files": um},
        "mac": mac,
        "files": [{"name": n, "size": a["size"], "url": a["browser_download_url"]} for n, a in sorted(assets.items())],
    }


def meeting_point():
    """The address of the meeting point (website/help/where.js), for the help
    page's Content-Security-Policy: the page may open that one and no other."""
    with open(os.path.join(HERE, "help/where.js")) as f:
        m = re.findall(r'^export const MEETING = "(wss?://[\w.-]+(?::[0-9]{1,5})?/[\w./-]*)";$', f.read(), re.M)
    if len(m) != 1:
        die("website/help/where.js has no MEETING address that fits")
    return m[0]


def fingerprints():
    keys = {}
    with open(os.path.join(ROOT, "keys/release/FINGERPRINTS")) as f:
        for line in f:
            k, _, v = line.strip().partition("=")
            keys[k] = v
    gpg = keys.get("GPG_FPR", "")
    if not re.fullmatch(r"[0-9A-F]{40}", gpg) or not re.fullmatch(r"[0-9a-f]{64}", keys.get("MLDSA_SHA256", "")):
        die("keys/release/FINGERPRINTS lacks GPG_FPR or MLDSA_SHA256")
    gpg = " ".join(gpg[i:i + 4] for i in range(0, 40, 4))
    return gpg[:24] + " " + gpg[24:], keys["MLDSA_SHA256"]


# ---- Pages

def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--out", default=os.path.join(ROOT, "out/site"))
    ap.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY", "shafqatu/Ferrix"))
    ap.add_argument("--base-url", help="where the site is served (default https://OWNER.github.io/NAME/)")
    # Off, so that nothing publishes the help page by chance: the meeting point has to
    # have a wss:// address first, and the user has to say so
    ap.add_argument("--help-page", action="store_true", help="the page for a friend without Ferrix too (not public yet)")
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--offline", action="store_true", help="no release (nothing is fetched)")
    g.add_argument("--releases", help="GitHub's list of releases, as JSON, instead of asking the API")
    a = ap.parse_args()
    if not re.fullmatch(r"[\w.-]+/[\w.-]+", a.repo):
        die(f"--repo {a.repo!r} isn't OWNER/NAME")
    owner, name = a.repo.split("/")
    base = a.base_url or f"https://{owner.lower()}.github.io/{name}/"
    base = base if base.endswith("/") else base + "/"
    repo_url = f"https://github.com/{a.repo}"
    token = os.environ.get("GITHUB_TOKEN") or os.environ.get("GH_TOKEN")

    if a.offline:
        rel = None
    else:
        try:
            if a.releases:
                with open(a.releases) as f:
                    listing = json.load(f)
            else:
                listing = get(f"https://api.github.com/repos/{a.repo}/releases?per_page=100", token)
            rel = release(a.repo, listing, token)
        except OSError as e:
            die(f"couldn't read the releases ({e}); --offline builds without them")

    out = os.path.abspath(a.out)
    if os.path.exists(out):
        shutil.rmtree(out)
    os.makedirs(out)
    pictures(out)
    fonts(out)
    gpg, mldsa = fingerprints()
    data = {"repoUrl": repo_url, "built": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%MZ"), "release": rel}
    blob = json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")
    fills = {"release_json": f'<script type="application/json" id="release-data">{blob}</script>',
             "repo_url": html.escape(repo_url), "base_url": html.escape(base),
             "gpg_fpr": gpg, "mldsa_sha256": mldsa}
    if a.help_page:
        fills["meeting_point"] = html.escape(meeting_point())
        shutil.copytree(os.path.join(HERE, "help"), os.path.join(out, "help"), ignore=shutil.ignore_patterns("build.sh", ".*"))
    for n in sorted(os.listdir(HERE)):
        if n == "help.html" and not a.help_page:
            continue
        src = os.path.join(HERE, n)
        if n.endswith(".html"):
            with open(src) as f:
                page = f.read()
            page = re.sub(r"\{\{(\w+)\}\}", lambda m: fills[m.group(1)], page)
            with open(os.path.join(out, n), "w") as f:
                f.write(page)
        elif n.endswith((".css", ".js")):
            shutil.copyfile(src, os.path.join(out, n))
    with open(os.path.join(out, ".nojekyll"), "w"):
        pass
    total = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(out) for f in fs)
    print(f"Built {out} ({total / 1e6:.1f} MB): " + (f"{rel['name']} ({rel['tag']}), "
          f"{len(rel['images'])} image(s), {len(rel['usbMaker']['files'])} USB Maker file(s)" if rel else "no release"))


if __name__ == "__main__":
    main()
