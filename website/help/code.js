// SPDX-License-Identifier: GPL-3.0-or-later
// The code a friend reads out: a number and three of the 256 pictures. Finding a
// picture by what was typed, and a whole code in pasted words (the same as
// src/friend/pictures.cpp does it).

/** For comparing: no capitals, accents, spaces or marks. */
export function plain(s) {
  return String(s).normalize("NFKD").toLowerCase().replace(/[^\p{L}\p{N}]/gu, "");
}

/** pictures.json, checked: what's drawn is our own, but a broken file must not break the page later. */
export function readPictures(list) {
  if (!Array.isArray(list) || list.length !== 256) throw new Error("pictures.json: not 256 pictures");
  const ids = new Set();
  const all = list.map((p) => {
    if (!p || !/^[a-z0-9]{2,16}$/.test(p.id) || ids.has(p.id) || typeof p.name !== "string" || !p.name || !/^#[0-9A-Fa-f]{6}$/.test(p.hue) ||
        ["a", "b", "c"].some((k) => typeof p[k] !== "string" || !/^[MmLlHhVvCcSsQqTtAaZz0-9eE+\-., ]*$/.test(p[k])))
      throw new Error("pictures.json: " + (p && p.id));
    ids.add(p.id);
    return { id: p.id, name: p.name, hue: p.hue, a: p.a, b: p.b, c: p.c, key: plain(p.name) };
  });
  return all.sort((x, y) => x.name.localeCompare(y.name));
}

/** The pictures that begin with what was typed, then those that have it inside; all for "". */
export function matching(pictures, typed) {
  const t = plain(typed);
  if (!t) return typed && String(typed).trim() ? [] : pictures.slice();
  const first = pictures.filter((p) => p.key.startsWith(t) || p.id.startsWith(t));
  const rest = t.length > 1 ? pictures.filter((p) => !first.includes(p) && p.key.includes(t)) : [];
  return first.concat(rest);
}

/** The one picture that was typed in full, or null. */
export function exactly(pictures, typed) {
  const t = plain(typed);
  return (t && (pictures.find((p) => p.key === t) || pictures.find((p) => p.id === t))) || null;
}

// The noughts of the scripts people here may type numbers in: Latin, Arabic, Persian and
// Urdu, Hindi, Bengali, full width
const NOUGHTS = [0x30, 0x660, 0x6f0, 0x966, 0x9e6, 0xff10];
function digit(c) {
  const n = c.codePointAt(0), nought = NOUGHTS.find((z) => n >= z && n <= z + 9);
  return nought === undefined ? "" : String(n - nought);
}

/** The digits in a text, as 0…9. */
export const digits = (s) => Array.from(String(s), digit).join("");

// Words between anything that isn't one; a name may be two of them ("bow tie")
const parted = (s) => s.split(/[\s,،、。\-.·();:/|"“”'‘’]+/u).filter(Boolean);

/** Whole names at the start of what was typed, with more after them: {ids, rest}. "teapot lantern an" has
 *  two and "an" left; "bow t" none, while there's a bow tie. */
export function leading(pictures, typed) {
  const ids = [];
  let parts = parted(String(typed));
  while (ids.length < 3) {
    const whole = plain(parts.join(" ")), more = /[\s,،、。\-.;]$/u.test(typed) ? 0 : 1;
    if (!parts.length || pictures.some((p) => p.key.startsWith(whole) && (p.key !== whole || more))) break;
    let one = null, take = Math.min(4, parts.length - (more ? 1 : 0));
    for (; take > 0; take--) if ((one = exactly(pictures, parts.slice(0, take).join(" ")))) break;
    if (!one) break;
    ids.push(one.id);
    parts = parts.slice(take);
  }
  return { ids, rest: parts.join(" ") };
}

/** "42 teapot lantern anchor", with whatever between them: {number, pictures: [id, id, id]}, or null. */
export function wholeCode(pictures, words) {
  const all = Array.from(String(words));
  if (all.length > 400) return null;
  let i = all.findIndex((c) => digit(c) !== ""), number = "";
  if (i < 0) return null;
  for (; i < all.length && digit(all[i]) !== ""; i++) number += digit(all[i]);
  if (number.length > 6) return null;
  const parts = parted(all.slice(i).join(""));
  const found = [];
  for (let p = 0; p < parts.length && found.length < 3;) {
    let one = null;
    for (let take = Math.min(4, parts.length - p); take > 0 && !one; take--) {
      one = exactly(pictures, parts.slice(p, p + take).join(" "));
      if (one) p += take;
    }
    if (!one) return null;
    found.push(one.id);
  }
  return found.length === 3 ? { number, pictures: found } : null;
}

/** The code as both computers prove it: "42-teapot-lantern-anchor". */
export const spelled = (code) => code.number + "-" + code.pictures.join("-");
export const isCode = (s) => /^[0-9]{1,6}(-[a-z0-9]{2,16}){3}$/.test(s);
