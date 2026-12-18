// SPDX-License-Identifier: GPL-3.0-or-later
// The friend's screen: the picture as large as it fits, what's covered, this
// side's marks over it, and what the mouse, a finger and the keys do there.
// Places are 0…1 of the picture.
import { Keyboard } from "./keys.js";
import { MAX_POINTS, MAX_TEXT, words } from "./rules.js";
import { say as text } from "./texts.js";

const SVG = "http://www.w3.org/2000/svg";
const TICK = 25;             // a pointer says where it is 40 times a second at most
const DRAW = 50;             // a line grows 20 times a second
const MARKS = 24;            // as many as the desktop keeps
const STILL = 8;             // a press that moved less than this many dots is a press
const RING = "M30 14C90 2 200 2 226 26c18 22-50 40-116 40C50 66 4 56 8 34 12 18 60 8 132 9";   // in a 240 by 72 box
const round = (v) => Math.round(v * 1e5) / 1e5;
const unit = (v) => Math.min(1, Math.max(0, v));

export class Screen {
  /** parts: the elements of help.html by id; say(message): to the other computer; mac: this is a Mac. */
  constructor(parts, { say, me, mac }) {
    Object.assign(this, parts, { say, mac });
    this.may = "see";
    this.tool = "point";
    this.off = false;         // paused, or not let in yet
    this.ratio = 16 / 10;
    this.name = "";
    this.list = [];           // marks: {id, kind, x, y, text, points}
    this.next = 1;
    this.keys = new Keyboard((m) => say(m), mac);
    this.buttons = 0;         // of the mouse, down over there: the browser's bits
    this.at = null;           // where the pointer is, not said yet
    this.wheel = { x: 0, y: 0 };
    this.stop = new AbortController();
    this.arrow.lastElementChild.textContent = me;
    this.#listen();
  }

  /** The visit is over: nothing stays down, nobody listens any more. */
  end() {
    this.stop.abort();
    this.watch.disconnect();
    for (const t of [this.ticking, this.drawing, this.redraw, this.press?.timer]) clearTimeout(t);
    this.video.srcObject = null;
    for (const e of [this.covers, this.marks, this.notes]) e.replaceChildren();
    this.writer.hidden = this.arrow.hidden = true;
    this.picture.classList.remove("keys");
  }

  show(stream) {
    this.video.srcObject = stream;
    this.video.play?.().catch(() => {});   // (it's muted: browsers let it start)
  }

  setName(name) { this.name = name; this.picture.setAttribute("aria-label", text("picture", name)); this.setCovered(this.rects ?? []); }

  setMay(may) {
    const was = this.may;
    if (was === "use" && may !== "use") this.#taken();
    this.may = may;
    if (may === "use" && was !== "use") this.setTool("use");
    else if (this.tool === "use" || may === "see") this.setTool("point");
    else this.#look();
  }
  setTool(tool) {
    if (tool === "use" && this.may !== "use") return;
    if (this.tool === "use" && tool !== "use") this.letGo();
    if (tool === "use") this.#gone();
    this.#unwrite();
    this.#endLine();
    this.tool = tool;
    this.#look();
    if (tool === "use") this.picture.focus({ preventScroll: true });
  }
  setPaused(on) {
    if (on) { this.#taken(); this.#unwrite(); this.#endLine(); }
    this.off = on;
    this.#look();
  }
  #look() {
    const p = this.picture;
    p.dataset.tool = this.tool;
    p.classList.toggle("off", this.off || this.may === "see");
    p.classList.toggle("keys", this.#using());
    if (!this.#marking() || this.tool !== "point") this.arrow.hidden = true;
  }
  #using() { return !this.off && this.may === "use" && this.tool === "use"; }
  #marking() { return !this.off && this.may !== "see" && this.tool !== "use"; }

  // ---- the picture's place

  setSize(w, h) { if (w > 0 && h > 0) { this.ratio = Math.min(20, Math.max(0.05, w / h)); this.layout(); } }
  layout() {
    const W = this.stage.clientWidth, H = this.stage.clientHeight;
    if (!W || !H) return;
    const w = Math.max(1, Math.round(Math.min(W, H * this.ratio))), h = Math.max(1, Math.round(Math.min(H, W / this.ratio)));
    Object.assign(this.picture.style, { width: w + "px", height: h + "px", left: Math.round((W - w) / 2) + "px", top: Math.round((H - h) / 2) + "px" });
    this.w = w;
    this.h = h;
    this.setCovered(this.rects ?? []);
    this.#draw();
  }

  /** Windows that nobody else may see: [x, y, w, h, …] */
  setCovered(rects) {
    this.rects = rects;
    const boxes = [];
    for (let i = 0; i + 3 < rects.length; i += 4) {
      const [x, y] = rects.slice(i, i + 2), w = Math.min(rects[i + 2], 1 - x), h = Math.min(rects[i + 3], 1 - y);
      const box = document.createElement("div"), lock = document.createElementNS(SVG, "svg"), d = document.createElementNS(SVG, "path"), b = document.createElement("b"), span = document.createElement("span");
      lock.setAttribute("viewBox", "0 0 24 24");
      lock.setAttribute("aria-hidden", "true");
      d.setAttribute("d", "M7 11V8a5 5 0 0 1 10 0v3 M5 11h14v10H5z");
      lock.append(d);
      b.textContent = text("covered");
      span.textContent = text("coveredText", this.name);
      box.append(lock, b, span);
      Object.assign(box.style, { left: x * 100 + "%", top: y * 100 + "%", width: w * 100 + "%", height: h * 100 + "%" });
      const W = w * (this.w ?? 0), H = h * (this.h ?? 0);
      box.classList.toggle("small", W < 190 || H < 140);
      box.classList.toggle("tiny", W < 80 || H < 76);
      if (H) lock.style.width = lock.style.height = Math.max(8, Math.min(34, H * 0.62, W * 0.62)) + "px";
      boxes.push(box);
    }
    this.covers.replaceChildren(...boxes);
  }

  // ---- this side's marks

  #mark(m) {
    const i = this.list.findIndex((x) => x.id === m.id);
    if (i >= 0) this.list[i] = m;
    else this.list.push(m);
    if (this.list.length > MARKS) this.list.shift();
    this.redraw ??= setTimeout(() => this.#draw(), 12);   // (a line grows faster than anyone can see)
    this.changed?.(this.list.length);
  }
  wipe() {
    this.list = [];
    this.line = null;
    this.#draw();
    this.changed?.(0);
  }
  #draw() {
    clearTimeout(this.redraw);
    this.redraw = null;
    const { w = 1, h = 1 } = this, paths = [], notes = [];
    this.marks.setAttribute("viewBox", `0 0 ${w} ${h}`);
    const path = (d, width, transform) => {
      for (const under of [true, false]) {   // a light edge, so that it's seen on any picture
        const p = document.createElementNS(SVG, "path");
        p.setAttribute("d", d);
        p.setAttribute("stroke-width", under ? width + 2.5 : width);
        if (transform) p.setAttribute("transform", transform);
        if (under) p.classList.add("under");
        paths.push(p);
      }
    };
    const thick = Math.min(5, Math.max(2.5, w / 260));
    for (const m of this.list) {
      if (m.kind === "ring") {
        const k = w * 0.17 / 240;   // as wide as in the drawing, on any window
        path(RING, thick, `translate(${m.x * w - 120 * k} ${m.y * h - 36 * k}) scale(${k})`);
      } else if (m.kind === "line") {
        let d = "";
        for (let i = 0; i < m.points.length; i += 2) d += (i ? "L" : "M") + (m.points[i] * w).toFixed(1) + " " + (m.points[i + 1] * h).toFixed(1);
        path(m.points.length > 2 ? d : d + "l0 0.1", thick);
      } else {
        const n = document.createElement("div");
        n.textContent = m.text;
        notes.push([n, m]);
      }
    }
    this.marks.replaceChildren(...paths);
    this.notes.replaceChildren(...notes.map(([n]) => n));
    for (const [n, m] of notes)
      n.style.transform = `translate(${Math.max(0, Math.min(m.x * w, w - n.offsetWidth - 4))}px, ${Math.max(0, Math.min(m.y * h, h - n.offsetHeight - 4))}px)`;
  }

  // ---- mouse, pen, finger

  #listen() {
    const signal = this.stop.signal, on = (what, names, f, more) => { for (const n of names.split(" ")) what.addEventListener(n, f, { signal, ...more }); };
    this.watch = new ResizeObserver(() => this.layout());
    this.watch.observe(this.stage);
    on(this.video, "resize loadedmetadata", () => this.setSize(this.video.videoWidth, this.video.videoHeight));
    on(this.picture, "pointerdown", (e) => this.#down(e));
    on(this.picture, "pointermove", (e) => this.#move(e));
    on(this.picture, "pointerup", (e) => this.#up(e));
    on(this.picture, "pointercancel lostpointercapture", (e) => this.#lost(e));
    on(this.picture, "pointerleave", () => { if (!this.line) this.#gone(); });
    on(this.picture, "contextmenu dragstart", (e) => e.preventDefault());
    on(this.picture, "wheel", (e) => this.#wheel(e), { passive: false });
    on(this.picture, "keydown keyup", (e) => this.#key(e));
    on(this.picture, "blur", () => this.letGo());
    on(window, "blur", () => this.letGo());
    on(document, "visibilitychange", () => { if (document.hidden) this.letGo(); });
    on(this.writer, "submit", (e) => { e.preventDefault(); this.#write(); });
    on(this.unwrite, "click", () => { this.#unwrite(); this.picture.focus({ preventScroll: true }); });
    on(this.words, "keydown", (e) => {
      if (e.key === "Escape") { e.preventDefault(); this.#unwrite(); this.picture.focus({ preventScroll: true }); }
      else if (e.key === "Enter" && !e.shiftKey && !e.isComposing) { e.preventDefault(); this.#write(); }
    });
  }

  #place(e) {
    const r = this.picture.getBoundingClientRect(), x = (e.clientX - r.left) / r.width, y = (e.clientY - r.top) / r.height;
    return { x: round(unit(x)), y: round(unit(y)), inside: x >= 0 && x <= 1 && y >= 0 && y <= 1 };
  }

  // The pointer stays this picture's until it lifts (it may have lifted already)
  #keep(e) { try { this.picture.setPointerCapture(e.pointerId); } catch { /* gone */ } }

  #down(e) {
    if (e.pointerType !== "mouse" && !e.isPrimary) return this.#second(e);
    e.preventDefault();
    this.picture.focus({ preventScroll: true });
    const at = this.#place(e);
    if (this.#using()) {
      this.#keep(e);
      if (e.pointerType === "touch") return this.#touch(e, at);
      this.#move(e);
      return this.#hold(e.buttons);
    }
    if (!this.#marking() || e.button !== 0) return;
    this.#move(e);
    if (this.tool === "note") return this.#ask(at);
    this.#keep(e);
    if (this.tool === "draw") {
      this.line = { id: this.next++, points: [at.x, at.y], fresh: [at.x, at.y] };
      this.#mark({ id: this.line.id, kind: "line", points: this.line.points });
    } else this.press = { x: e.clientX, y: e.clientY, at };
  }

  #move(e) {
    if (e.pointerType !== "mouse" && !e.isPrimary) return this.#scroll(e);
    const at = this.#place(e);
    if (this.#using()) {
      if (e.pointerType === "touch") return this.#dragged(e, at);
      if (at.inside || this.buttons) this.#tell(at);
      if (this.picture.hasPointerCapture(e.pointerId)) this.#hold(e.buttons);   // (a second button comes as a move)
      return;
    }
    if (!this.#marking()) return;
    this.spot = { x: at.x, y: at.y };
    if (this.tool === "point") {
      this.arrow.hidden = !at.inside;
      this.arrow.style.transform = `translate(${at.x * this.w - 3}px, ${at.y * this.h - 2}px)`;
    }
    this.#tell(at);
    if (this.line) for (const c of e.getCoalescedEvents?.().concat(e) ?? [e]) this.#grow(this.#place(c));
  }

  #up(e) {
    if (e.pointerType !== "mouse" && !e.isPrimary) { this.two = null; return; }
    if (this.#using()) return e.pointerType === "touch" ? this.#lifted() : (this.#move(e), this.#hold(e.buttons));
    if (this.line) return this.#endLine();
    const p = this.press;
    this.press = null;
    if (!p || !this.#marking() || Math.hypot(e.clientX - p.x, e.clientY - p.y) > STILL) return;
    this.#ring(p.at);
  }
  #ring({ x, y }) {
    const id = this.next++;
    this.say({ t: "ring", id, x, y });
    this.#mark({ id, kind: "ring", x, y });
  }

  #lost() {
    this.#endLine();
    if (this.press) { clearTimeout(this.press.timer); this.press = null; }
    if (this.buttons) this.#hold(0);
  }

  // The pointer left the picture
  #gone() {
    this.arrow.hidden = true;
    this.at = null;
    if (this.pointed) this.say({ t: "away" });
    this.pointed = false;
  }

  // Where it is now: at once, then no more often than every tick
  #tell(at) {
    this.at = at;
    if (!this.ticking) this.#tick();
  }
  #tick() {
    this.ticking = 0;
    const { at, wheel } = this, using = this.#using();
    if (!at && !wheel.x && !wheel.y) return;
    if (at && (using || this.#marking())) {
      this.say({ t: using ? "move" : "at", x: at.x, y: at.y });
      if (!using) this.pointed = true;
    }
    this.at = null;
    if (wheel.x || wheel.y) {
      const some = (v) => round(Math.min(100, Math.max(-100, v)));
      if (using) this.say({ t: "wheel", x: some(wheel.x), y: some(wheel.y) });
      this.wheel = { x: 0, y: 0 };
    }
    this.ticking = setTimeout(() => this.#tick(), TICK);
  }
  #now() { clearTimeout(this.ticking); this.#tick(); }   // before a button: it's pressed where it is

  #hold(bits) {
    if (bits === this.buttons) return;
    if (this.at) this.#now();
    for (const [bit, n] of [[1, 1], [4, 2], [2, 3]])
      if ((bits ^ this.buttons) & bit) this.say({ t: "button", n, on: Boolean(bits & bit) });
    this.buttons = bits & 7;
  }

  // A second finger: no click and no drag any more, the two of them scroll
  #second(e) {
    if (!this.#using()) return;
    e.preventDefault();
    this.#keep(e);
    this.#lost();
    this.two = { id: e.pointerId, x: e.clientX, y: e.clientY };
  }
  #scroll(e) {
    const t = this.two;
    if (t?.id !== e.pointerId || !this.#using()) return;
    this.wheel.x += (t.x - e.clientX) / 40;
    this.wheel.y += (t.y - e.clientY) / 40;
    this.two = { id: t.id, x: e.clientX, y: e.clientY };
    if (!this.ticking) this.#tick();
  }

  // A finger: a short press is a click, a long one the right button, a move a drag
  #touch(e, at) {
    clearTimeout(this.press?.timer);
    this.#tell(at);
    this.press = { x: e.clientX, y: e.clientY, timer: setTimeout(() => { this.press = null; this.#hold(2); this.#hold(0); }, 600) };
  }
  #dragged(e, at) {
    if (this.press && Math.hypot(e.clientX - this.press.x, e.clientY - this.press.y) > STILL) {
      clearTimeout(this.press.timer);
      this.press = null;
      this.#hold(1);
    }
    if (this.buttons) this.#tell(at);
  }
  #lifted() {
    if (this.press) { clearTimeout(this.press.timer); this.press = null; this.#hold(1); }
    this.#hold(0);
  }

  #wheel(e) {
    e.preventDefault();
    if (!this.#using()) return;
    // Notches; down and right are positive
    const k = e.deltaMode === 1 ? 1 / 3 : e.deltaMode === 2 ? 3 : 1 / 100;
    this.wheel.x += e.deltaX * k;
    this.wheel.y += e.deltaY * k;
    this.#tell(this.#place(e));
  }

  // ---- drawing, writing

  #grow({ x, y }) {
    const l = this.line, n = l.points.length;
    if (Math.abs(x - l.points[n - 2]) + Math.abs(y - l.points[n - 1]) < 0.002 || n >= 4000) return;
    l.points.push(x, y);
    l.fresh.push(x, y);
    this.#mark({ id: l.id, kind: "line", points: l.points });
    if (l.fresh.length >= 2 * MAX_POINTS) this.#sayLine();
    else this.drawing ??= setTimeout(() => this.#sayLine(), DRAW);
  }
  #sayLine() {
    clearTimeout(this.drawing);
    this.drawing = null;
    if (!this.line?.fresh.length) return;
    this.say({ t: "draw", id: this.line.id, p: this.line.fresh });
    this.line.fresh = [];
  }
  #endLine() {
    if (!this.line) return;
    this.#sayLine();
    this.line = null;
  }

  #ask(at) {
    this.noteAt = at;
    this.words.value = "";
    this.words.setAttribute("aria-label", text("noteWords"));
    this.words.placeholder = text("noteWords");
    this.writer.hidden = false;
    const W = this.stage.clientWidth, H = this.stage.clientHeight, w = this.writer.offsetWidth, h = this.writer.offsetHeight;
    this.writer.style.left = Math.max(10, Math.min(this.picture.offsetLeft + at.x * this.w, W - w - 10)) + "px";
    this.writer.style.top = Math.max(10, Math.min(this.picture.offsetTop + at.y * this.h, H - h - 10)) + "px";
    setTimeout(() => this.words.focus(), 0);   // (the press itself takes the focus first)
  }
  #unwrite() { this.writer.hidden = true; }
  #write() {
    const s = Array.from(this.words.value.replace(/\r\n?/g, "\n").replace(/[\t\p{Zs}]/gu, " ").trim()).slice(0, MAX_TEXT).join("").trim();
    this.#unwrite();
    this.picture.focus({ preventScroll: true });
    if (!words(s, MAX_TEXT, true) || !this.#marking()) return;
    const id = this.next++, { x, y } = this.noteAt;
    this.say({ t: "note", id, x, y, s });
    this.#mark({ id, kind: "note", x, y, text: s });
  }

  // ---- keys

  #key(e) {
    if (!this.#using()) return this.#byKeys(e);
    // The way back out of the picture, for who has only a keyboard
    if (e.type === "keydown" && e.ctrlKey && e.altKey && e.shiftKey) {
      e.preventDefault();
      this.letGo();
      return this.out?.();
    }
    if (this.keys.event(e)) { e.preventDefault(); e.stopPropagation(); }
  }

  // Pointing without a mouse: the arrow keys move the pointer, Enter or Space presses
  #byKeys(e) {
    const step = e.shiftKey ? 0.005 : 0.025, way = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, -step], ArrowDown: [0, step] }[e.key];
    const press = e.key === "Enter" || e.key === " ";
    if (!this.#marking() || this.tool === "draw" || e.ctrlKey || e.metaKey || e.altKey || (!way && !press)) return;
    e.preventDefault();
    if (e.type !== "keydown") return;
    const p = this.spot ?? { x: 0.5, y: 0.5 }, at = this.spot = way ? { x: round(unit(p.x + way[0])), y: round(unit(p.y + way[1])) } : p;
    this.arrow.hidden = false;
    this.arrow.style.transform = `translate(${at.x * this.w - 3}px, ${at.y * this.h - 2}px)`;
    this.#tell(at);
    if (!press || e.repeat) return;
    if (this.tool === "note") this.#ask(at);
    else this.#ring(at);
  }

  /** Nothing of ours stays down over there. */
  letGo() {
    clearTimeout(this.press?.timer);
    this.press = null;
    if (this.buttons) this.#hold(0);
    this.keys.letGo();
  }
  // It was taken back: the other side let go of everything itself
  #taken() {
    clearTimeout(this.press?.timer);
    this.press = null;
    this.buttons = 0;
    this.keys.forget();
  }
}
