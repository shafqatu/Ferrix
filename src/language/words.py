#!/usr/bin/env python3
"""Ferrix's words in other languages (src/language/translations).

(scripts/translations.py runs this; the image's build runs "build" from
src/language/CMakeLists.txt, where only src/ is there.)

    scripts/translations.py todo ur ferrix-files [ferrix-shell…]
        the programs' texts that aren't in Urdu yet, as a file to fill in:
        out/translations/ur-todo.json {"English": ""} (a list of two, one and
        more, for a text that counts something: "%n item(s)")
    scripts/translations.py add ur FILE.json [FOLDER]
        put a filled-in file away: each text into translations/ur/<the source
        folder it comes from>.json
    scripts/translations.py take ur BATCH [try]
        the same for a numbered batch, out/translations/batches/BATCH.jsonl,
        translated as {"12": "…"} in batches/ur-BATCH*.json ("try": only look)
    scripts/translations.py check [ur]
        every program in programs.txt: what's missing, and what looks wrong (a
        lost %1, a lost link, a text that's still English)
    scripts/translations.py build OUTDIR
        ferrix_ur.qm, ferrix_ps.qm and programs.txt, as the image has them
        (src/language/CMakeLists.txt runs this; needs nothing but Python)

A program speaks a language only when programs.txt says so, which is when all
its texts are there: no app is half in one language and half in another.

The texts of a program are those of every file it's built from (asked of the
build folder of "make compile"), read by Qt's own lupdate (qt6-l10n-tools, in
the build VM only). One English text has one translation, whatever file it
stands in; "Open@@verb" beside "Open" in a translation file is for a text
whose disambiguation (qsTr's second argument) is "verb".
"""
import json
import os
import re
import unicodedata
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

HOME = Path(__file__).resolve().parent / "translations"
ROOT = HOME.parent.parent.parent
OUT = ROOT / "out/translations"
DEV = os.environ.get("FERRIX_DEV_DIR", "/var/tmp/ferrix-dev")
LANGUAGES = ("ur", "ps")


# ---------- the texts in the sources ----------

def in_vm():
    """lupdate and the build folder are in the build VM."""
    if sys.platform == "darwin":
        sys.exit(subprocess.run(["limactl", "shell", "--workdir", str(ROOT), "ferrix-build", "python3", str(Path(__file__).resolve()), *sys.argv[1:]]).returncode)


def sources_of(program):
    r = subprocess.run(["ninja", "-C", DEV, "-t", "inputs", program], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"{program} isn't in the build folder {DEV} (make compile)\n{r.stderr}")
    files = set()
    for line in r.stdout.splitlines():
        p = Path(line.strip().strip('"'))
        if not p.is_absolute():
            p = (Path(DEV) / p)
        try:
            p = p.resolve()
            p.relative_to(ROOT / "src")
        except ValueError:
            continue
        if p.suffix in (".qml", ".js", ".cpp", ".h", ".mjs"):
            files.add(p)
            if p.suffix == ".cpp" and p.with_suffix(".h").exists():
                files.add(p.with_suffix(".h"))
    # Headers with words of their own that a .cpp brings in
    for p in list(files):
        if p.suffix != ".cpp" and p.suffix != ".h":
            continue
        for name in re.findall(r'#include "([^"]+\.h)"', p.read_text(errors="replace")):
            for d in (p.parent, ROOT / "src/common"):
                if (d / name).exists():
                    files.add((d / name).resolve())
    return files


def texts_of(files):
    """{(English, disambiguation): {"n": counts, "folders": [...]}}"""
    OUT.mkdir(parents=True, exist_ok=True)
    work = Path(os.environ.get("TMPDIR", "/tmp")) / f"ferrix-words-{os.getpid()}"
    work.mkdir(exist_ok=True)
    lst, ts = work / "files.txt", work / "words.ts"
    lst.write_text("\n".join(str(f) for f in sorted(files)))
    subprocess.run(["/usr/lib/qt6/bin/lupdate", f"@{lst}", "-no-obsolete", "-locations", "absolute", "-ts", str(ts)],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    found = {}
    for m in ET.parse(ts).getroot().iter("message"):
        s = m.find("source").text or ""
        if not s:
            continue
        c = m.find("comment")
        e = found.setdefault((s, (c.text or "") if c is not None else ""), {"n": False, "folders": set(), "at": []})
        e["n"] |= m.get("numerus") == "yes"
        for loc in m.iter("location"):
            p = (ts.parent / loc.get("filename")).resolve()
            try:
                e["folders"].add(p.relative_to(ROOT / "src").parts[0])
                e["at"].append(f"{p.relative_to(ROOT / 'src')}:{loc.get('line')}")
            except ValueError:
                pass
    for f in (lst, ts):
        f.unlink()
    work.rmdir()
    # Ferrix Help's pages are data, not code (src/help/pages, Pages.js says
    # how they're translated): their words, and the words people search them
    # by, which translators write as people would type them
    for f in sorted(files):
        if f.parent != ROOT / "src/help/pages" or f.suffix != ".js":
            continue
        for no, line in enumerate(f.read_text().splitlines(), 1):
            if line.lstrip().startswith("//"):
                continue
            for m in HELP_FIELD.finditer(line):
                text = json.loads(f'"{m[2]}"')
                if not text:
                    continue
                e = found.setdefault((text, HELP_SEARCH if m[1] in ("words", "sure") else ""), {"n": False, "folders": set(), "at": []})
                e["folders"].add("help")
                e["at"].append(f"{f.relative_to(ROOT / 'src')}:{no}")
    return found


HELP_FIELD = re.compile(r'\b(q|words|sure|t|note|say|label|name|line)\s*:\s*"((?:[^"\\]|\\.)*)"')
HELP_SEARCH = "help search words"


def key(s, c):
    return f"{s}@@{c}" if c else s


# ---------- the translations ----------

def read(lang):
    words = {}
    for f in sorted((HOME / lang).glob("*.json")):
        for k, v in json.loads(f.read_text()).items():
            if k in words and words[k] != v:
                sys.exit(f"“{k}” is translated twice, differently: in {f.name} and before it")
            words[k] = v
    return words


def have(words, s, c):
    return words.get(key(s, c)) or words.get(s)


def programs():
    out = {}
    f = HOME / "programs.txt"
    for line in f.read_text().splitlines() if f.exists() else []:
        line = line.split("#")[0].split()
        if line:
            out[line[0]] = line[1:]
    return out


def wrong(s, t, n):
    """What's suspicious about a translation, or None."""
    for one in t if isinstance(t, list) else [t]:
        want = sorted(set(re.findall(r"%L?(\d)", s)))
        got = sorted(set(re.findall(r"%L?(\d)", one)))
        if want != got:
            return f"its %1… are {got}, not {want}"
        if n and "%n" in s and "%n" not in one and "%Ln" not in one and not isinstance(t, list):
            return "no %n"
        if sorted(re.findall(r"</?\w+", s)) != sorted(re.findall(r"</?\w+", one)):
            return "its tags differ"
        if s.count("\n") != one.count("\n"):
            return "its lines differ"
        if not re.search(r"[؀-ۿ]", one) and re.search(r"[a-z]{3}", s) and s != one:
            return "no Arabic letter in it"
    if n != isinstance(t, list):
        return "it should be a list of two (one, more)" if n else "it shouldn't be a list"
    return None


def todo(lang, names):
    in_vm()
    words = read(lang)
    files = set()
    for p in names:
        files |= sources_of(p)
    texts = texts_of(files)
    left = {key(s, c): (["", ""] if e["n"] else "") for (s, c), e in texts.items() if not have(words, s, c)}
    f = OUT / f"{lang}-todo.json"
    f.write_text(json.dumps(left, ensure_ascii=False, indent=0) + "\n")
    (OUT / "places.json").write_text(json.dumps({key(s, c): sorted(e["at"])[:3] for (s, c), e in texts.items()}, ensure_ascii=False))
    (OUT / "folders.json").write_text(json.dumps({key(s, c): sorted(e["folders"]) for (s, c), e in texts.items()}, ensure_ascii=False))
    print(f"{len(texts)} texts in {' '.join(names)}, {len(left)} not in {lang} yet: {f.relative_to(ROOT)}")


def add(lang, file, folder=None):
    new = json.loads(Path(file).read_text())
    known = OUT / "folders.json"
    where = json.loads(known.read_text()) if known.exists() else {}
    words = read(lang)
    files, kept = {}, 0
    for k, v in new.items():
        if not v or v == ["", ""]:
            continue
        if words.get(k) == v:
            continue
        # A text of several folders goes with the shared ones
        f = folder or ("common" if len(where.get(k, [])) != 1 else where[k][0])
        files.setdefault(f, {})[k] = v
        kept += 1
    (HOME / lang).mkdir(parents=True, exist_ok=True)
    # (a corrected text stays in the file it was in)
    for f in (HOME / lang).glob("*.json"):
        d = json.loads(f.read_text())
        changed = False
        for group in files.values():
            for k in [k for k in group if k in d]:
                d[k] = group.pop(k)
                changed = True
        if changed:
            f.write_text(json.dumps(dict(sorted(d.items())), ensure_ascii=False, indent=1) + "\n")
    for name, group in files.items():
        f = HOME / lang / f"{name}.json"
        d = json.loads(f.read_text()) if f.exists() else {}
        d.update(group)
        f.write_text(json.dumps(dict(sorted(d.items())), ensure_ascii=False, indent=1) + "\n")
    print(f"{kept} texts put into {lang}")


ARABIC = "يكهىة"                    # in Urdu: the Arabic forms of its letters
FOREIGN = {"ur": ARABIC + "ېۍګړښځڅډټڼ", "ps": "یہۓٹڈڑگںىك"}


def letters(lang, t):
    """Letters that belong to the other language, or to Arabic."""
    return "".join(sorted({c for one in (t if isinstance(t, list) else [t]) for c in one if c in FOREIGN[lang]}))


def take(lang, batch, trying):
    texts, new, got = {}, {}, {}
    for line in (OUT / f"batches/{batch}.jsonl").read_text().splitlines():
        o = json.loads(line)
        texts[str(o["id"])] = o
    for f in sorted((OUT / "batches").glob(f"{lang}-{batch}*.json")):
        try:
            got.update(json.loads(f.read_text()))
        except ValueError as e:
            sys.exit(f"{f.name} isn't JSON: {e}")
    odd = 0
    for i, o in texts.items():
        t = got.get(i)
        if not t:
            continue
        w = wrong(o["en"], t, bool(o.get("counts")))
        if not w and (l := letters(lang, t)):
            w = f"letters of another language: {' '.join(l)}"
        if w:
            odd += 1
            print(f"  {i}: {w}: {o['en'][:70]!r} -> {str(t)[:90]}")
        new[key(o["en"], o.get("meaning", ""))] = t
    missing = [i for i in texts if not got.get(i)]
    print(f"{batch} {lang}: {len(new)} of {len(texts)} translated, {odd} to look at" + (f"; missing: {' '.join(missing[:40])}" if missing else ""))
    if not trying:
        f = OUT / f"{lang}-{batch}-words.json"
        f.write_text(json.dumps(new, ensure_ascii=False))
        add(lang, f)


def check(langs):
    in_vm()
    bad = 0
    speak = programs()
    for lang in langs or LANGUAGES:
        words = read(lang)
        for program, spoken in speak.items():
            if lang not in spoken:
                continue
            texts = texts_of(sources_of(program))
            missing = [key(s, c) for (s, c), e in texts.items() if not have(words, s, c)]
            odd = [(key(s, c), w) for (s, c), e in texts.items() if (t := have(words, s, c)) and (w := wrong(s, t, e["n"]))]
            print(f"{program} {lang}: {len(texts)} texts, {len(missing)} missing, {len(odd)} to look at")
            for k in missing[:20]:
                print("   missing:", k[:110].replace("\n", "⏎"))
            for k, w in odd[:40]:
                print(f"   {w}:", k[:90].replace("\n", "⏎"))
            bad += len(missing) + len(odd)
    sys.exit(1 if bad else 0)


# ---------- .qm, the file Qt reads ----------

# Names of people, files and places keep their own direction inside a sentence
# read from the right: each %1 stands between Unicode's "first strong isolate"
# and "pop directional isolate". Texts that become names of files don't.
# Numbers come in the digits the person reads: %L1 for %1, %Ln for %n.
PLAIN = {"%1 copy", "%1 copy %2", "%1 (%2)", "Copy of %1", "%1.zip"}


def isolated(s, text):
    if s in PLAIN:
        return text
    text = re.sub(r"%L?(\d)", r"%L\1", text).replace("%n", "%Ln")
    text = re.sub(r"%L\d", lambda m: chr(0x2068) + m[0] + chr(0x2069), text)
    # A translation that starts with a Latin word ("Ferrix کیمرا", "VPN: …")
    # would be laid out from the left: a right-to-left mark in front makes
    # the line start at the right, as the rest of the language does
    return chr(0x200F) + text if first_strong(text) == "L" and re.search(r"[\u0600-\u06FF]", text) else text


def first_strong(text):
    """The Unicode bidi class of the first letter that decides a line's direction."""
    depth = 0
    for c in text:
        if c in "\u2066\u2067\u2068":
            depth += 1
        elif c == "\u2069":
            depth = max(0, depth - 1)
        elif depth == 0:
            k = unicodedata.bidirectional(c)
            if k == "L":
                return "L"
            if k in ("R", "AL"):
                return "R"
    return None


def qm(lang, words, path):
    def elf(data):
        h = 0
        for b in data:
            h = ((h << 4) + b) & 0xFFFFFFFF
            g = h & 0xF0000000
            if g:
                h ^= g >> 24
            h &= ~g & 0xFFFFFFFF
        return h or 1

    messages, offsets = b"", []
    for k, v in sorted(words.items()):
        s, _, c = k.partition("@@")
        s8, c8 = s.encode(), c.encode()
        offsets.append((elf(s8 + c8), len(messages)))
        for t in v if isinstance(v, list) else [v]:
            u = isolated(s, t).encode("utf-16-be")
            messages += struct.pack(">BI", 3, len(u)) + u
        if c8:
            messages += struct.pack(">BI", 8, len(c8)) + c8
        messages += struct.pack(">BI", 6, len(s8)) + s8 + b"\x01"
    hashes = b"".join(struct.pack(">II", h, o) for h, o in sorted(offsets))
    out = bytes.fromhex("3cb86418caef9c95cd211cbf60a1bddd")
    code = {"ur": "ur_PK", "ps": "ps_PK"}[lang].encode()
    for tag, data in ((0xA7, code), (0x42, hashes), (0x69, messages), (0x88, b"\x01\x01")):
        out += struct.pack(">BI", tag, len(data)) + data
    path.write_bytes(out)


def build(outdir):
    d = Path(outdir)
    d.mkdir(parents=True, exist_ok=True)
    for lang in LANGUAGES:
        qm(lang, read(lang), d / f"ferrix_{lang}.qm")
    (d / "programs.txt").write_text("".join(f"{p} {' '.join(l)}\n" for p, l in sorted(programs().items()) if l))


def main():
    a = sys.argv[1:]
    if len(a) >= 3 and a[0] == "todo":
        todo(a[1], a[2:])
    elif len(a) in (3, 4) and a[0] == "add":
        add(*a[1:])
    elif len(a) in (3, 4) and a[0] == "take":
        take(a[1], a[2], len(a) == 4)
    elif a and a[0] == "check":
        check(a[1:])
    elif len(a) == 2 and a[0] == "build":
        build(a[1])
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
