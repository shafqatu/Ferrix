#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""From pictures.json, where the 256 pictures of a spoken code are drawn and named:

    ../picturenames.cpp            their names, for the translators
    ../../../website/help/pictures.json   the pictures for the help page, smaller

    python3 src/friend/pictures/make.py [--check]

A picture is three outlines in a 100 by 100 box, drawn in this order: b (light),
a (its hue), both with a 2.4 line; c, a line 5 wide. The ids are part of the code
and never change; a name may.
"""
import json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
pictures = json.load(open(os.path.join(HERE, "pictures.json"), encoding="utf-8"))
ids = [p["id"] for p in pictures]
assert len(ids) == len(set(ids)) == 256 and all(re.fullmatch(r"[a-z0-9]{2,16}", i) for i in ids)
assert len({p["name"].lower() for p in pictures}) == 256

names = ["// SPDX-License-Identifier: GPL-3.0-or-later", "// Made by pictures/make.py from pictures/pictures.json: don't change it here.",
         '#include "pictures.h"', "", "namespace friendpictures", "{", "const Name kNames[kCount] = {"]
for p in pictures:
    names.append("    //: A picture in a code that's read out on the phone: one short, plain word, unlike the other pictures' names%s"
                 % ((". Here: " + p["hint"]) if p["hint"] else ""))
    names.append('    {"%s", QT_TRANSLATE_NOOP("FriendPictures", "%s")},' % (p["id"], p["name"]))
names += ["};", "}", ""]
page = "[\n" + ",\n".join(json.dumps({k: p[k] for k in ("id", "name", "hue", "b", "a", "c")}, separators=(",", ":"), ensure_ascii=False) for p in pictures) + "\n]\n"
made = {os.path.join(HERE, "../picturenames.cpp"): "\n".join(names), os.path.join(HERE, "../../../website/help/pictures.json"): page}
for path, text in made.items():
    if "--check" in sys.argv:
        if open(path, encoding="utf-8").read() != text:
            sys.exit(f"{os.path.normpath(path)} isn't what make.py makes")
    else:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w", encoding="utf-8").write(text)
