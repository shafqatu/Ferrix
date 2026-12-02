// Ferrix USB Maker's window: the board "USB Maker" on the Ferrix design
// canvas, driven by the Rust engine (usb-maker/core) through Tauri.
'use strict';

// ---------------------------------------------------------------- backend
const T = window.__TAURI__;
const api = T
  ? {
      invoke: (cmd, args) => T.core.invoke(cmd, args),
      listen: (name, cb) => T.event.listen(name, (e) => cb(e.payload)),
      chooseFile: () => T.dialog.open({ multiple: false, directory: false, title: 'Choose a Ferrix image', filters: [{ name: 'Disk images', extensions: ['raw', 'img', 'zst', 'xz'] }] }),
      win: T.window.getCurrentWindow()
    }
  : window.FerrixMock;

// ---------------------------------------------------------------- state
const S = {
  info: { computer: 'macOS', theme: 'Frosted', version: '', releases: false, autotest: null },
  step: 'Image',
  image: null,
  imageError: null,
  checking: false,
  disks: [],
  sel: null,
  allowLarge: false,
  typed: '',
  stage: null,
  progress: { done: 0, total: 0, rate: 0 },
  summary: null,
  failure: null,
  notice: null,
  writing: false,
  stopAsk: false,
  dragOver: false
};

// ---------------------------------------------------------------- helpers
const esc = (v) => String(v ?? '').replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]);

function fmtSize(bytes) {
  const gb = bytes / 1e9;
  if (gb >= 1000) return (gb / 1000).toFixed(1) + ' TB';
  if (gb >= 10) return Math.round(gb) + ' GB';
  if (gb >= 1) return gb.toFixed(1) + ' GB';
  return Math.round(bytes / 1e6) + ' MB';
}

const DAYS = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'];
const MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
function fmtDate(secs) {
  const d = new Date(secs * 1000);
  const hm = String(d.getHours()).padStart(2, '0') + ':' + String(d.getMinutes()).padStart(2, '0');
  return `${DAYS[d.getDay()]} ${d.getDate()} ${MONTHS[d.getMonth()]} ${d.getFullYear()} at ${hm}`;
}
function fmtAgo(secs) {
  const s = Math.max(0, Date.now() / 1000 - secs);
  if (s < 90) return 'just now';
  if (s < 5400) return Math.round(s / 60) + ' minutes ago';
  if (s < 129600) return Math.round(s / 3600) + ' hours ago';
  return Math.round(s / 86400) + ' days ago';
}
function fmtLeft(bytesLeft, rate) {
  if (!rate) return 'working out the time left';
  const sec = bytesLeft / rate;
  if (sec >= 90) return 'about ' + Math.round(sec / 60) + ' minutes left';
  if (sec >= 50) return 'about a minute left';
  return 'about ' + Math.max(5, Math.round(sec / 5) * 5) + ' seconds left';
}
const fmtRate = (r) => (r >= 1e6 ? Math.round(r / 1e6) + ' MB/s' : Math.round(r / 1e3) + ' kB/s');
const sha = (h) => (h ? h.match(/.{8}/g).slice(0, 2).join(' ') + ' … ' + h.match(/.{8}/g).slice(-2).join(' ') : '');
// The smallest usual stick size that holds the image (sticks hold a bit
// less than their label says).
function stickFor(bytes) {
  for (const n of [1, 2, 4, 8, 16, 32, 64, 128, 256]) if (n * 0.93e9 >= bytes) return n + ' GB';
  return fmtSize(bytes);
}
const LARGE = 300e9;
const normName = (s) => String(s || '').trim().toLowerCase().replace(/^\/dev\//, '').replace(/\s+/g, '');
function announce(text) {
  const el = document.getElementById('announce');
  if (el) el.textContent = text;
}

// ---------------------------------------------------------------- theme
const THEMES = ferrixThemes();
function rgba(hex, a) {
  const h = String(hex).replace('#', '');
  if (h.length !== 6) return hex;
  const n = parseInt(h, 16);
  return `rgba(${(n >> 16) & 255},${(n >> 8) & 255},${n & 255},${a})`;
}

function tokens(name) {
  const t = { ...(THEMES[name] || THEMES.Frosted) };
  const glass = name === 'Glass', mono = name === 'Mono', unix = name === 'Unix Classic', gray = name === 'Gray Classic';
  const classic = unix || gray;
  const square = (t.winRadius ?? 0) === 0;
  const accent = mono ? '#000000' : glass ? '#2563EB' : t.accent;
  const hard = unix ? '#2A2D38' : '#000000';
  const c = {
    r: square ? 0 : 10, ir: square ? 0 : 8, fr: square ? 0 : 6, segR: square ? 0 : 7, barR: square ? 0 : 6, chipR: square ? 0 : 5,
    dotR: square && !mono ? '0' : '50%', tileR: square ? '0' : t.tileRadius - 2 + 'px',
    mono: "'JetBrains Mono', ui-monospace, monospace",
    line: unix ? '#5E6373' : gray ? '#999999' : mono ? '#000000' : 'rgba(15,23,42,0.13)',
    cardBg: glass ? '#F4F7FB' : t.cardBg,
    cardBorder: glass ? '1px solid rgba(15,23,42,0.10)' : t.cardBorder,
    cardShadow: unix ? 'inset 1px 1px 0 #E6E8EE, inset -1px -1px 0 #5E6373' : 'none',
    segBg: glass ? 'rgba(15,23,42,0.07)' : t.segBg, segSelBg: glass ? '#FFFFFF' : t.segSelBg, segSelText: glass ? '#0F172A' : t.segSelText,
    segText: glass ? '#475569' : t.segText, segShadow: glass ? '0 1px 2px rgba(15,23,42,0.16)' : t.segShadow,
    sBg: glass ? '#FFFFFF' : t.sBg, sText: glass ? '#0F172A' : t.sText, sBorder: glass ? '1px solid rgba(15,23,42,0.18)' : t.sBorder, sShadow: glass ? 'none' : t.sShadow,
    pBg: t.pBg ?? accent, pText: t.pText, pBorder: t.pBorder, pShadow: t.pShadow,
    fieldBg: glass ? '#FFFFFF' : t.fieldBg, fieldText: glass ? '#0F172A' : t.fieldText,
    accent, ok: glass ? '#16A34A' : t.okDot,
    okTint: mono ? '#FFFFFF' : rgba(glass ? '#16A34A' : t.okDot, 0.12), okRing: mono ? '2px solid #000000' : 'none',
    track: glass ? 'rgba(15,23,42,0.08)' : mono ? '#FFFFFF' : t.segBg,
    trackBorder: mono ? '1px solid #000000' : classic ? '1px solid ' + hard : 'none',
    fill: mono ? 'repeating-linear-gradient(45deg, #000000 0 3px, #FFFFFF 3px 5px)' : classic ? accent : t.pBg ?? accent,
    dropBorder: '2px dashed ' + (mono ? '#000000' : classic ? '#5E6373' : 'rgba(15,23,42,0.22)'),
    chipBg: mono ? '#FFFFFF' : unix ? '#B4B8C5' : gray ? '#E4E4E4' : 'rgba(15,23,42,0.06)',
    chipBorder: mono || classic ? '1px solid ' + hard : 'none',
    tileBg: mono ? '#FFFFFF' : unix ? '#B4B8C5' : gray ? '#DDDDDD' : rgba(accent, 0.11),
    tileInk: mono ? '#000000' : classic ? '#111111' : accent,
    tileBorder: mono || classic ? '1px solid ' + hard : 'none',
    selTint: mono ? '#FFFFFF' : unix ? '#C9CEDB' : gray ? '#E6E6F7' : rgba(accent, 0.07),
    danger: mono ? '#000000' : t.danger,
    warn: mono ? { bg: '#FFFFFF', border: '1px solid #000000', text: '#000000', icon: '#000000' }
      : unix ? { bg: '#D9CFA8', border: '1px solid #2A2D38', text: '#111111', icon: '#7A4E00' }
      : gray ? { bg: '#FFF6D5', border: '1px solid #000000', text: '#000000', icon: '#8A5A00' }
      : { bg: '#FFFBEB', border: '1px solid #FCD34D', text: '#78350F', icon: '#B45309' },
    dz: mono ? { bg: '#FFFFFF', border: '2px solid #000000', text: '#000000', icon: '#000000' }
      : unix ? { bg: '#CDB9BE', border: '1px solid #2A2D38', text: '#111111', icon: '#9B2335' }
      : gray ? { bg: '#FFE9E9', border: '1px solid #000000', text: '#000000', icon: '#B00000' }
      : { bg: '#FEF2F2', border: '1px solid #FECACA', text: '#7F1D1D', icon: '#DC2626' }
  };
  const mark = mono ? { metal: false, ink: '#000000', accent: '#000000' }
    : classic ? { metal: false, ink: '#2A2D38', accent: '#5D6F99' }
    : { metal: true };
  return { t, c, mark, name };
}

// ---------------------------------------------------------------- icons
const ICON = {
  download: 'M12 4v11 M7 10l5 5l5-5 M5 20h14',
  upload: 'M12 15V4 M7 9l5-5l5 5 M5 20h14',
  file: 'M14 3H7a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V8z M14 3v5h5 M9 13h6 M9 17h4',
  stick: 'M7 11h10v9a2 2 0 0 1-2 2H9a2 2 0 0 1-2-2z M9 11V4h6v7 M11 6.5v1.5 M13 6.5v1.5',
  card: 'M7 3h7l4 4v13a1 1 0 0 1-1 1H7a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z M10 3v3 M12.5 3v3',
  drive: 'M4 7a2 2 0 0 1 2-2h12a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2z M4 13h16 M16.5 16h.5',
  check: 'M5 12l5 5L20 7',
  warn: 'M12 3l9.5 17h-19z M12 10v4 M12 17.5v.5',
  stop: 'M12 3a9 9 0 1 0 0 18a9 9 0 1 0 0-18z M12 8v5 M12 16v.5',
  folder: 'M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z',
  shield: 'M12 3l8 3v6c0 4.5-3.4 8.3-8 9c-4.6-.7-8-4.5-8-9V6z M9.5 12l2 2l3.5-3.5',
  close: 'M6 6l12 12 M18 6L6 18',
  minimize: 'M5 12h14'
};
const svg = (d, size, color, width = 2, extra = '') =>
  `<svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="${color}" stroke-width="${width}" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true" ${extra}><path d="${d}"/></svg>`;
const spinner = (size, color, width = 2.6) =>
  `<svg class="fxspin" width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="${color}" stroke-width="${width}" stroke-linecap="round" aria-hidden="true"><path d="M12 3a9 9 0 1 1-9 9"/></svg>`;

let markSeq = 0;
function mark(k, size) {
  if (k.mark.metal) return `<img src="mark-metal.svg" width="${size}" height="${size}" alt="Ferrix" style="display:block">`;
  const id = 'fxm' + ++markSeq;
  return `<svg width="${size}" height="${size}" viewBox="0 0 100 100" role="img" aria-label="Ferrix"><defs><mask id="${id}" maskUnits="userSpaceOnUse" x="0" y="0" width="100" height="100"><rect x="0" y="0" width="100" height="100" fill="#FFFFFF"/><path d="M50 45 L50 35 M54.33 52.5 L62.99 57.5 M45.67 52.5 L37.01 57.5" fill="none" stroke="#000000" stroke-width="6" stroke-linecap="round"/><path d="M46 33 a4 4 0 1 0 8 0 a4 4 0 1 0 -8 0 M60.72 58.5 a4 4 0 1 0 8 0 a4 4 0 1 0 -8 0 M31.28 58.5 a4 4 0 1 0 8 0 a4 4 0 1 0 -8 0 M45.5 50 a4.5 4.5 0 1 0 9 0 a4.5 4.5 0 1 0 -9 0" fill="#000000"/></mask></defs><circle cx="50" cy="50" r="41" fill="none" stroke="${k.mark.ink}" stroke-width="10"/><circle cx="50" cy="50" r="25" fill="${k.mark.accent}" mask="url(#${id})"/></svg>`;
}

// ---------------------------------------------------------------- pieces
function button(k, label, act, kind = 'secondary', opts = {}) {
  const { c, t } = k;
  const s = {
    primary: [c.pBg, c.pText, c.pBorder, c.pShadow, 600],
    secondary: [c.sBg, c.sText, c.sBorder, c.sShadow, 400],
    danger: [c.danger, '#FFFFFF', 'none', k.name === 'Mono' ? '0 0 0 2px #FFFFFF, 0 0 0 3px #000000' : 'none', 600],
    text: ['transparent', t.cMuted, 'none', 'none', 400]
  }[kind];
  const off = !!opts.disabled;
  return `<button type="button" data-act="${act}" ${opts.arg != null ? `data-arg="${esc(opts.arg)}"` : ''} ${opts.id ? `id="${opts.id}"` : ''} ${off ? 'disabled' : ''} style="height:${opts.small ? 28 : 32}px;padding:0 ${opts.small ? 12 : 16}px;border:${s[2]};border-radius:${t.pRadius}px;background:${s[0]};color:${s[1]};box-shadow:${s[3]};opacity:${off ? 0.45 : 1};font-size:${opts.small ? 12 : 13}px;font-weight:${s[4]};${opts.style || ''}">${esc(label)}</button>`;
}

const card = (k, inner, style = '', label = '') =>
  `<section ${label ? `aria-label="${esc(label)}"` : ''} style="border-radius:${k.c.r}px;background:${k.c.cardBg};border:${k.c.cardBorder};box-shadow:${k.c.cardShadow};${style}">${inner}</section>`;

const tile = (k, icon, size, glyph) =>
  `<span aria-hidden="true" style="width:${size}px;height:${size}px;flex-shrink:0;box-sizing:border-box;border-radius:${k.c.tileR};background:${k.c.tileBg};border:${k.c.tileBorder};color:${k.c.tileInk};display:flex;align-items:center;justify-content:center;">${svg(icon, glyph, 'currentColor', 1.8)}</span>`;

function banner(k, kind, title, text) {
  const z = kind === 'danger' ? k.c.dz : k.c.warn;
  return `<div role="${kind === 'danger' ? 'alert' : 'note'}" style="display:flex;gap:12px;align-items:flex-start;padding:12px 14px;border-radius:${k.c.ir}px;background:${z.bg};border:${z.border};color:${z.text};">
    ${svg(kind === 'danger' ? ICON.stop : ICON.warn, 20, z.icon, 2, 'style="flex-shrink:0"')}
    <span style="display:flex;flex-direction:column;gap:3px;line-height:1.45;"><span style="font-weight:600;">${esc(title)}</span>${text ? `<span>${esc(text)}</span>` : ''}</span>
  </div>`;
}

const h2 = (text, size = 18) => `<h2 style="font-size:${size}px;font-weight:600;">${esc(text)}</h2>`;
const muted = (k, text, style = '') => `<span style="color:${k.t.cMuted};${style}">${esc(text)}</span>`;

// ---------------------------------------------------------------- per-system words
function sys() {
  return {
    Windows: {
      perm: 'Windows asks whether to let Ferrix USB Maker make changes to this device. Choose Yes.',
      next: 'Next, Windows asks whether to let Ferrix USB Maker make changes.'
    },
    macOS: {
      perm: 'macOS asks for an administrator’s name and password in its own window.',
      next: 'Next, macOS asks for an administrator’s password.'
    },
    Linux: {
      perm: 'Your system asks for an administrator’s password. On Ferrix it’s Ferrix’s own password card.',
      next: 'Next, your system asks for an administrator’s password.'
    }
  }[S.info.computer] || { perm: 'Your computer asks for permission.', next: 'Next, your computer asks for permission.' };
}

// ---------------------------------------------------------------- disks
function volumeLine(v) {
  const letter = S.info.computer === 'Windows' && v.mount ? ` (${v.mount.replace(/\\$/, '')})` : '';
  const name = (v.label || 'Untitled') + letter;
  const parts = [name];
  if (v.fs) parts.push(v.fs);
  if (v.used != null) parts.push(fmtSize(v.used) + ' of files');
  return parts.join(' · ');
}
function nowOnIt(d) {
  if (!d.volumes.length) return 'Nothing readable on it';
  const first = volumeLine(d.volumes[0]);
  return d.volumes.length > 1 ? `${first} + ${d.volumes.length - 1} more` : first;
}
function assess(d) {
  const need = S.image ? S.image.size : 0;
  if (need && d.size < need) return { ok: false, why: `Too small: the image needs ${fmtSize(need)}` };
  if (d.size > LARGE && !S.allowLarge) return { ok: false, why: 'Over 300 GB, so probably not a USB stick' };
  if (d.size > LARGE) return { ok: true, why: 'Large disk: make sure it’s the one you mean' };
  return { ok: true, why: nowOnIt(d) };
}
const chosen = () => S.disks.find((d) => d.id === S.sel) || null;

// ---------------------------------------------------------------- screens
function screenImage(k) {
  const { c, t } = k;
  const dl = S.info.releases
    ? `<span style="line-height:1.5;">Ferrix releases appear here, checked against Ferrix’s signature before anything is erased.</span><span style="flex-grow:1"></span>${button(k, 'Download', 'download', 'primary', { style: 'align-self:flex-start' })}`
    : `<span style="line-height:1.5;color:${t.cMuted};">No Ferrix release is published yet. When there is one, it’s downloaded here, checked against Ferrix’s signature, then written.</span><span style="flex-grow:1"></span>${button(k, 'Download', 'download', 'primary', { disabled: true, style: 'align-self:flex-start' })}`;
  const err = S.imageError ? banner(k, 'danger', S.imageError.message, S.imageError.detail || '') : '';
  return `
    ${h2('Which Ferrix goes on the stick?')}
    <div style="display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:14px;">
      ${card(k, `<span style="display:flex;align-items:center;gap:10px;">${tile(k, ICON.download, 32, 18)}<span style="font-size:14px;font-weight:600;">Download Ferrix</span></span>${dl}`, `display:flex;flex-direction:column;gap:10px;min-height:${S.imageError ? 210 : 270}px;box-sizing:border-box;padding:16px;`, 'Download Ferrix')}
      ${card(k, `<span style="display:flex;align-items:center;gap:10px;">${tile(k, ICON.file, 32, 18)}<span style="font-size:14px;font-weight:600;">Use an image file</span></span>
        <div class="drop ${S.dragOver ? 'over' : ''}" style="flex-grow:1;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:8px;box-sizing:border-box;padding:14px;border:${c.dropBorder};border-radius:${c.ir}px;text-align:center;">
          ${S.checking ? spinner(28, c.accent) : svg(ICON.upload, 30, t.cMuted, 1.6)}
          <span style="font-weight:500;">${S.checking ? 'Looking at the image…' : 'Drop a Ferrix image here'}</span>
          ${muted(k, '.raw or .img, also compressed (.xz, .zst)', 'font-size:12px')}
          ${button(k, 'Choose file…', 'choose')}
        </div>`, `display:flex;flex-direction:column;gap:10px;min-height:${S.imageError ? 210 : 270}px;box-sizing:border-box;padding:16px;`, 'Use an image file')}
    </div>
    ${err}
    ${muted(k, 'You choose the USB stick next. Nothing is erased until you confirm.', 'font-size:12px')}`;
}

function archLabel(img) {
  if (img.arch === 'x86_64') return 'Ferrix for 64-bit PCs with UEFI (x86_64)';
  if (img.arch === 'arm64') return 'Ferrix for 64-bit ARM computers with UEFI (arm64)';
  return 'Disk image';
}

function screenReady(k) {
  const { c } = k;
  const img = S.image;
  const checks = [];
  if (img.ferrix) checks.push('A Ferrix disk image: a startup (EFI) partition and a Ferrix system partition');
  if (img.compression !== 'none') checks.push(`Packed with ${img.compression === 'zstd' ? 'zstd' : 'xz'} (${fmtSize(img.fileSize)}): unpacked as it’s written`);
  if (!img.incomplete) checks.push(`Fits on sticks of ${stickFor(img.size)} or more`);
  let notes = '';
  if (img.incomplete) {
    const table = img.gpt ? img.gpt.diskBytes : 0;
    notes += banner(k, 'danger', 'This image looks incomplete, or is still being built', `Its partition table describes ${fmtSize(table)} but the file holds ${fmtSize(img.size)}. Wait for the build to finish, or build it again.`);
  } else if (!img.ferrix) {
    notes += banner(k, 'warn', 'This doesn’t look like a Ferrix image', 'It has no startup (EFI) partition with a Ferrix system next to it. It can still be written, if you’re sure it’s the right file.');
  }
  if (img.newerBuild) {
    const where = img.newerBuild.path.split(/[\\/]/).slice(-3, -1).join('/');
    notes += banner(k, 'warn', 'A newer Ferrix build is next to this one', `${where} was built ${fmtDate(img.newerBuild.built)}, after this image, so this one may be missing recent work. Build a fresh USB image first, or write this one anyway.`);
  }
  return `
    ${h2('This goes on the stick')}
    ${card(k, `${tile(k, ICON.file, 46, 24)}
      <span style="display:flex;flex-direction:column;gap:3px;flex-grow:1;min-width:0;">
        <span style="font-size:14px;font-weight:600;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;" title="${esc(img.path)}">${esc(img.fileName)}</span>
        ${muted(k, `${fmtSize(img.size)} · ${archLabel(img)}`)}
        ${muted(k, `Built ${fmtDate(img.built)} (${fmtAgo(img.built)})`)}
      </span>
      ${button(k, 'Choose another…', 'choose', 'secondary', { style: 'flex-shrink:0' })}`, 'display:flex;align-items:center;gap:14px;padding:16px;', 'Image')}
    <ul aria-label="What was checked" style="margin:0;padding:0;list-style:none;display:flex;flex-direction:column;gap:6px;">
      ${checks.map((x) => `<li style="display:flex;align-items:center;gap:10px;">${svg(ICON.check, 16, c.ok, 2.6)}<span>${esc(x)}</span></li>`).join('')}
    </ul>
    ${notes}`;
}

function screenNoStick(k) {
  const { c, t } = k;
  return `
    ${h2('Plug in a USB stick')}
    <div style="flex-grow:1;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:12px;text-align:center;">
      ${tile(k, ICON.stick, 84, 44)}
      <span style="display:flex;align-items:center;gap:8px;font-weight:500;">${spinner(16, c.accent)} Waiting for a USB stick of ${S.image ? stickFor(S.image.size) : '8 GB'} or more…</span>
      <span style="max-width:420px;line-height:1.5;color:${t.cMuted};">Everything on it will be erased, so use one without files you need. It shows up here as soon as it’s plugged in.</span>
    </div>`;
}

function screenStick(k) {
  const { c, t } = k;
  const rows = S.disks.map((d) => {
    const a = assess(d);
    const on = a.ok && S.sel === d.id;
    const icon = d.bus === 'SD card' ? ICON.card : d.size > LARGE ? ICON.drive : ICON.stick;
    return `<button type="button" role="radio" aria-checked="${on}" ${a.ok ? '' : 'disabled'} data-act="pick" data-arg="${esc(d.id)}" class="row"
      style="display:grid;grid-template-columns:18px 36px minmax(0,1fr) auto;align-items:center;gap:12px;padding:9px 14px;border-radius:${c.ir}px;border:${c.cardBorder};background:${on ? c.selTint : c.cardBg};box-shadow:${on ? '0 0 0 2px ' + c.accent : 'none'};color:${t.cText};text-align:left;font-size:13px;opacity:${a.ok ? 1 : 0.5};">
      <span aria-hidden="true" style="width:16px;height:16px;box-sizing:border-box;border-radius:${c.dotR};border:${on ? '5px solid ' + c.accent : '1.5px solid ' + c.line};background:${on || k.name === 'Mono' ? '#FFFFFF' : 'transparent'};"></span>
      ${tile(k, icon, 36, 20)}
      <span style="display:flex;flex-direction:column;gap:2px;min-width:0;">
        <span style="font-weight:600;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;">${esc(d.name)} · ${fmtSize(d.size)}</span>
        <span style="font-size:12px;color:${t.cMuted};overflow:hidden;text-overflow:ellipsis;white-space:nowrap;">${esc(d.bus)} · ${esc(a.why)}</span>
      </span>
      <span style="padding:3px 8px;border-radius:${c.chipR}px;background:${c.chipBg};border:${c.chipBorder};font-family:${c.mono};font-size:12px;">${esc(d.displayId)}</span>
    </button>`;
  });
  return `
    <span style="display:flex;flex-direction:column;gap:4px;">
      ${h2('Choose the USB stick')}
      ${muted(k, 'Only USB sticks and other removable disks are listed. This computer’s own disks never are.')}
    </span>
    ${S.notice ? banner(k, 'warn', S.notice, '') : ''}
    <div role="radiogroup" aria-label="USB sticks" style="display:flex;flex-direction:column;gap:8px;overflow-y:auto;min-height:0;padding:2px;">${rows.join('')}</div>
    <label style="display:flex;align-items:center;gap:8px;font-size:12px;color:${t.cMuted};">
      <input type="checkbox" data-act="large" ${S.allowLarge ? 'checked' : ''} style="margin:0;">
      Allow disks over 300 GB (usually backup drives, not USB sticks)
    </label>`;
}

function screenConfirm(k) {
  const { c, t } = k;
  const d = chosen();
  const img = S.image;
  const ok = normName(S.typed) !== '' && normName(S.typed) === normName(d.shortName);
  const vols = d.volumes.length
    ? d.volumes.map((v) => `<span style="display:flex;align-items:center;gap:10px;">${svg(ICON.folder, 18, t.cMuted, 1.8)}<span style="display:flex;flex-direction:column;gap:2px;min-width:0;"><span style="overflow:hidden;text-overflow:ellipsis;white-space:nowrap;">${esc(volumeLine(v))}</span>${v.size ? `<span style="font-size:12px;color:${t.cMuted};">${fmtSize(v.size)} partition</span>` : ''}</span></span>`).join('')
    : `<span style="display:flex;align-items:center;gap:10px;">${svg(ICON.folder, 18, t.cMuted, 1.8)}<span>Nothing readable on it</span></span>`;
  const mounted = d.volumes.find((v) => v.mount);
  return `
    <div style="display:flex;gap:14px;align-items:flex-start;padding:14px 16px;border-radius:${c.r}px;background:${c.dz.bg};border:${c.dz.border};color:${c.dz.text};">
      ${svg(ICON.warn, 26, c.dz.icon, 2, 'style="flex-shrink:0"')}
      <span style="display:flex;flex-direction:column;gap:4px;min-width:0;">
        <span style="font-size:18px;font-weight:600;">Erase “${esc(d.name)}” and write Ferrix?</span>
        <span style="line-height:1.5;">Everything on this ${fmtSize(d.size)} stick is erased and replaced with Ferrix. This can’t be undone.</span>
      </span>
    </div>
    <div style="display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:12px;">
      ${card(k, `<span style="font-weight:600;">On the stick now</span>${vols}${mounted ? button(k, 'Show its files', 'showFiles', 'secondary', { small: true, arg: mounted.mount, style: 'align-self:flex-start' }) : ''}`, 'display:flex;flex-direction:column;gap:8px;padding:12px 14px;min-width:0;', 'On the stick now')}
      ${card(k, `<span style="color:${t.cMuted};">USB stick</span><span>${esc(d.name)} · ${fmtSize(d.size)} · ${esc(d.displayId)}</span>
        <span style="color:${t.cMuted};">Image</span><span style="overflow:hidden;text-overflow:ellipsis;">${esc(img.fileName)} · ${fmtSize(img.size)}</span>
        <span style="color:${t.cMuted};">Built</span><span>${esc(fmtDate(img.built))}</span>`, 'display:grid;grid-template-columns:74px minmax(0,1fr);gap:6px 10px;align-content:start;padding:12px 14px;', 'What happens')}
    </div>
    <div style="display:flex;flex-direction:column;gap:6px;">
      <label for="usb-confirm" style="font-weight:500;">To confirm, type the stick’s short name: <span style="padding:2px 7px;border-radius:${c.chipR}px;background:${c.chipBg};border:${c.chipBorder};font-family:${c.mono};font-size:12px;">${esc(d.shortName)}</span></label>
      <span style="display:flex;align-items:center;gap:10px;">
        <input id="usb-confirm" value="${esc(S.typed)}" autocomplete="off" autocapitalize="off" spellcheck="false"
          style="width:220px;height:34px;padding:0 10px;box-sizing:border-box;border-radius:${c.fr}px;border:2px solid ${c.accent};background:${c.fieldBg};color:${c.fieldText};font-family:${c.mono};font-size:14px;outline:none;">
        <span id="typed-ok" style="display:${ok ? 'flex' : 'none'};align-items:center;gap:6px;color:${c.ok};font-weight:500;">${svg(ICON.check, 16, 'currentColor', 2.6)}Matches</span>
      </span>
    </div>
    ${muted(k, `${sys().next} If the stick is unplugged or another one is plugged in, you’re asked again.`, 'font-size:12px;line-height:1.5')}`;
}

function screenPermission(k) {
  const { c } = k;
  const d = chosen();
  return `
    <div style="flex-grow:1;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:12px;text-align:center;">
      <span aria-hidden="true" style="position:relative;width:64px;height:64px;display:flex;align-items:center;justify-content:center;color:${c.tileInk};">
        <span style="position:absolute;left:0;top:0;">${spinner(64, c.accent, 1.2)}</span>
        ${svg(ICON.shield, 28, 'currentColor', 1.8)}
      </span>
      ${h2('Waiting for permission')}
      <span style="max-width:460px;line-height:1.5;">${esc(sys().perm)}</span>
      ${muted(k, `Ferrix USB Maker needs it to write to ${d ? d.name : 'the stick'} directly. It’s used for this stick only, and not kept.`, 'max-width:460px;font-size:12px;line-height:1.5')}
    </div>`;
}

const STAGES = [
  ['Got the stick ready', 'Unmounted it and cleared its old partition table'],
  ['Writing Ferrix', 'Straight to the stick'],
  ['Checking every byte', 'Reading the stick back and comparing fingerprints (SHA-256)'],
  ['Ejecting', 'So it’s safe to unplug']
];
function stageIndex() {
  return { preparing: 0, writing: 1, verifying: 2, ejecting: 3 }[S.stage] ?? 0;
}
function progressNumbers() {
  const p = S.progress;
  const verifying = S.stage === 'verifying' || S.stage === 'ejecting';
  const pct = S.stage === 'preparing' ? 0 : S.stage === 'ejecting' ? 100 : p.total ? Math.min(100, Math.floor((p.done / p.total) * 100)) : 0;
  const line = S.stage === 'preparing' ? 'Getting the stick ready…'
    : S.stage === 'ejecting' ? 'Ejecting the stick…'
    : `${fmtSize(p.done)} of ${fmtSize(p.total)}${verifying ? ' read back' : ''} · ${fmtRate(p.rate)} · ${fmtLeft(p.total - p.done, p.rate)}`;
  return { pct, line };
}
function stagesHtml(k) {
  const { c, t } = k;
  const at = stageIndex();
  return STAGES.map(([label, sub], i) => {
    const icon = i < at ? svg(ICON.check, 18, c.ok, 2.6) : i === at ? spinner(16, c.accent, 2.8) : `<span style="width:12px;height:12px;box-sizing:border-box;border-radius:${c.dotR};border:1.5px solid ${c.line};"></span>`;
    const subText = i === 1 && S.image ? `${fmtSize(S.image.size)}, straight to the stick` : sub;
    return `<li ${i === at ? 'aria-current="step"' : ''} style="display:flex;align-items:center;gap:12px;padding:8px 0;border-top:${i === 0 ? 'none' : '1px solid ' + c.line};">
      <span aria-hidden="true" style="width:18px;height:18px;flex-shrink:0;display:flex;align-items:center;justify-content:center;">${icon}</span>
      <span style="display:flex;flex-direction:column;gap:2px;"><span style="font-weight:${i === at ? 600 : 400};color:${i > at ? t.cMuted : t.cText};">${label}</span><span style="font-size:12px;color:${t.cMuted};">${esc(subText)}</span></span>
    </li>`;
  }).join('');
}
function screenProgress(k) {
  const { c } = k;
  const d = chosen();
  const name = d ? d.name : 'the stick';
  const verifying = S.stage === 'verifying' || S.stage === 'ejecting';
  const { pct, line } = progressNumbers();
  return `
    ${h2(verifying ? 'Checking ' + name : 'Writing Ferrix to ' + name)}
    <div style="display:flex;flex-direction:column;gap:8px;">
      <span style="display:flex;align-items:baseline;gap:12px;"><span id="pct" style="font-size:32px;font-weight:600;">${pct}%</span><span id="pline" style="color:${k.t.cMuted};">${esc(line)}</span></span>
      <div class="bar" role="progressbar" aria-label="${verifying ? 'Checking' : 'Writing'}" aria-valuemin="0" aria-valuemax="100" aria-valuenow="${pct}" id="bar" style="height:12px;box-sizing:border-box;border-radius:${c.barR}px;background:${c.track};border:${c.trackBorder};overflow:hidden;">
        <span id="fill" style="display:block;height:100%;width:${pct}%;background:${c.fill};"></span>
      </div>
    </div>
    <ol id="stages" aria-label="Stages" style="margin:0;padding:4px 16px;list-style:none;display:flex;flex-direction:column;border-radius:${c.r}px;background:${c.cardBg};border:${c.cardBorder};box-shadow:${c.cardShadow};">${stagesHtml(k)}</ol>
    ${muted(k, verifying ? 'Reading back what was written, past any cache. So far the stick matches.' : 'Keep the stick plugged in. You can use the computer meanwhile.', 'font-size:12px')}`;
}

function screenDone(k) {
  const { c, t } = k;
  const s = S.summary || {};
  const win = S.info.computer === 'Windows'
    ? `<li>If Windows offers to format the stick, choose <strong style="font-weight:600;">Cancel</strong>: it can’t read Ferrix’s partitions, and formatting would erase them.</li>` : '';
  return `
    <div style="display:flex;align-items:center;gap:14px;">
      <span aria-hidden="true" style="width:44px;height:44px;flex-shrink:0;box-sizing:border-box;border-radius:${c.dotR};background:${c.okTint};border:${c.okRing};color:${c.ok};display:flex;align-items:center;justify-content:center;">${svg(ICON.check, 24, 'currentColor', 2.6)}</span>
      <span style="display:flex;flex-direction:column;gap:3px;">
        ${h2('Ferrix is on the stick', 20)}
        ${muted(k, s.verified ? `Every byte on ${s.diskName} matches the image. It’s ejected, so you can unplug it now.` : `Ferrix was written to ${s.diskName}, but not checked. It’s ejected, so you can unplug it now.`)}
      </span>
    </div>
    ${card(k, `<span style="font-weight:600;">Starting a PC from the stick</span>
      <ol style="margin:0;padding-left:20px;display:flex;flex-direction:column;gap:6px;line-height:1.45;">
        <li>Turn <strong style="font-weight:600;">Secure Boot</strong> off in the PC’s firmware settings. Ferrix isn’t signed yet.</li>
        <li>Plug in the stick and open the boot menu while the PC starts: usually F12 (Dell, Lenovo, Gigabyte), F11 (MSI), F8 (ASUS), F9 or Esc (HP).</li>
        <li>Choose the USB stick’s UEFI entry. Ferrix’s menu shows for 4 seconds.</li>
        <li>No login screen (some NVIDIA cards)? Restart and choose <strong style="font-weight:600;">Ferrix (safe graphics)</strong>.</li>
        ${win}
      </ol>
      <span style="font-size:12px;color:${t.cMuted};">Test builds sign in as <span style="font-family:${c.mono};">dev</span> with the password <span style="font-family:${c.mono};">ferrix</span>, which everyone knows.</span>`, 'display:flex;flex-direction:column;gap:8px;padding:14px 16px;', 'Starting a PC from the stick')}
    <span style="font-family:${c.mono};font-size:11px;color:${t.cMuted};-webkit-user-select:text;user-select:text;" title="${esc(s.sha256 || '')}">SHA-256 ${esc(sha(s.sha256))}</span>`;
}

const PROBLEM_TITLES = {
  mismatch: 'The stick doesn’t match the image',
  unplugged: 'The stick was unplugged',
  changed: 'A different stick is plugged in',
  permission: 'Permission wasn’t given',
  busy: 'Something is using the stick',
  imageChanged: 'The image changed while it was written',
  imageIncomplete: 'This image looks incomplete',
  imageUnreadable: 'The image couldn’t be read',
  tooSmall: 'The stick is too small',
  tooLarge: 'That disk is over 300 GB',
  notConfirmed: 'The short name didn’t match',
  cancelled: 'Writing was stopped',
  io: 'Writing failed'
};
function screenProblem(k) {
  const { c, t } = k;
  const f = S.failure || { code: 'io', message: 'Something went wrong.' };
  const tips = f.code === 'mismatch'
    ? ['Try again. A loose plug can cause this.', 'Use another stick, preferably a well-known make.', 'Don’t trust this stick with files until it passes a capacity test.']
    : f.code === 'busy' ? ['Close any windows showing the stick’s files, then try again.']
    : f.code === 'permission' ? ['Try again, and allow Ferrix USB Maker to make changes when asked.']
    : f.code === 'unplugged' || f.code === 'changed' ? ['Plug the stick in again and choose it once more.']
    : ['Try again, or use another stick.'];
  return `
    <div style="display:flex;gap:14px;align-items:flex-start;padding:14px 16px;border-radius:${c.r}px;background:${c.dz.bg};border:${c.dz.border};color:${c.dz.text};">
      ${svg(ICON.stop, 26, c.dz.icon, 2, 'style="flex-shrink:0"')}
      <span role="alert" style="display:flex;flex-direction:column;gap:4px;">
        <span style="font-size:18px;font-weight:600;">${esc(PROBLEM_TITLES[f.code] || 'Writing failed')}</span>
        <span style="line-height:1.5;">${esc(f.message)}</span>
      </span>
    </div>
    ${card(k, `<span style="font-weight:600;">What you can do</span><ul style="margin:0;padding-left:18px;display:flex;flex-direction:column;gap:5px;line-height:1.45;">${tips.map((x) => `<li>${esc(x)}</li>`).join('')}</ul>`, 'display:flex;flex-direction:column;gap:6px;padding:14px 16px;', 'What you can do')}
    ${f.detail ? `<span style="font-family:${c.mono};font-size:11px;color:${t.cMuted};-webkit-user-select:text;user-select:text;word-break:break-all;">${esc(f.detail)}</span>` : ''}`;
}

function stopDialog(k) {
  const { t } = k;
  const checking = S.stage === 'verifying';
  return `<div style="position:absolute;inset:38px 0 0 0;background:${t.ovBg};display:flex;align-items:center;justify-content:center;">
    <div role="alertdialog" aria-label="${checking ? 'Skip the check?' : 'Stop writing?'}" style="width:420px;box-sizing:border-box;padding:20px;display:flex;flex-direction:column;gap:12px;border-radius:${t.popRadius}px;background:${t.popSolid === '#1E3A5F' ? '#FFFFFF' : t.popSolid};border:${t.popBorder};box-shadow:${t.popShadow};color:${t.cText};">
      <span style="font-size:16px;font-weight:600;">${checking ? 'Skip the check?' : 'Stop writing?'}</span>
      <span style="line-height:1.5;">${checking ? 'Ferrix is written. The check makes sure the stick really kept every byte.' : S.stage === 'permission' ? 'Nothing has been written yet.' : 'The stick won’t start a PC until it’s written again, and its old files are already gone.'}</span>
      <div style="display:flex;justify-content:flex-end;gap:8px;">${button(k, checking ? 'Keep checking' : 'Keep writing', 'keepWriting', 'secondary')}${button(k, checking ? 'Skip' : 'Stop', 'stopNow', checking ? 'secondary' : 'danger')}</div>
    </div>
  </div>`;
}

// ---------------------------------------------------------------- the window
function footer(k) {
  const ready = S.image && !S.image.incomplete;
  const d = chosen();
  const okTyped = d && normName(S.typed) !== '' && normName(S.typed) === normName(d.shortName);
  const f = {
    Image: [[], [button(k, 'Next', 'next', 'primary', { disabled: true })]],
    'Image ready': [[button(k, 'Back', 'toImage')], [button(k, 'Next', 'toStick', 'primary', { disabled: !ready })]],
    'No stick': [[button(k, 'Back', 'toReady')], [button(k, 'Next', 'next', 'primary', { disabled: true })]],
    Stick: [[button(k, 'Back', 'toReady')], [button(k, 'Next', 'toConfirm', 'primary', { disabled: !d || !assess(d).ok })]],
    Confirm: [[button(k, 'Back', 'toStick')], [button(k, 'Erase and write', 'write', 'danger', { disabled: !okTyped, id: 'write-btn' })]],
    Permission: [[button(k, 'Cancel', 'askStop')], []],
    Writing: [[button(k, 'Stop', 'askStop')], []],
    Verifying: [[button(k, 'Skip the check', 'askStop', 'text')], []],
    Done: [[button(k, 'Make another stick', 'another')], [button(k, 'Done', 'quit', 'primary')]],
    Problem: [[button(k, 'Choose another stick', 'toStick')], [button(k, 'Try again', 'retry', 'primary')]]
  }[S.step] || [[], []];
  return `<div style="display:flex;align-items:center;gap:8px;flex-shrink:0;padding:12px 0 14px;border-top:1px solid ${k.c.line};">${f[0].join('')}<span style="flex-grow:1"></span>${f[1].join('')}</div>`;
}

function stepper(k) {
  const { c, t } = k;
  const phase = { Image: 1, 'Image ready': 1, 'No stick': 2, Stick: 2, Confirm: 3, Permission: 3, Writing: 3, Verifying: 3, Problem: 3, Done: 4 }[S.step] || 1;
  return `<ol aria-label="Steps" style="display:flex;align-items:center;gap:6px;margin:0;padding:0;list-style:none;">${['Image', 'USB stick', 'Write']
    .map((label, i) => {
      const n = i + 1, done = n < phase, cur = n === phase;
      return `<li ${cur ? 'aria-current="step"' : ''} style="display:flex;align-items:center;gap:6px;">
        ${i ? `<span aria-hidden="true" style="width:16px;height:1px;background:${c.line};"></span>` : ''}
        <span style="width:20px;height:20px;box-sizing:border-box;border-radius:${c.dotR};display:flex;align-items:center;justify-content:center;font-size:11px;font-weight:600;background:${cur ? c.accent : 'transparent'};color:${cur ? '#FFFFFF' : done ? c.ok : t.cMuted};border:1.5px solid ${cur ? c.accent : done ? c.ok : c.line};">${done ? svg(ICON.check, 11, 'currentColor', 3.2) : n}</span>
        <span style="font-size:12px;font-weight:${cur ? 600 : 400};color:${cur ? t.cText : t.cMuted};">${label}${done ? '<span class="sr-only"> (done)</span>' : ''}</span>
      </li>`;
    })
    .join('')}</ol>`;
}

function windowButtons(k, order) {
  const { t } = k;
  const b = (act, label, icon) =>
    `<button type="button" data-act="${act}" aria-label="${label}" style="width:${t.wbSize}px;height:${t.wbSize}px;padding:0;border:${t.wbBorder};border-radius:${t.wbRadius};background:${t.wbBg};box-shadow:${t.wbShadow};display:flex;align-items:center;justify-content:center;color:${t.wbGlyph};">${svg(icon, 8, 'currentColor', 3.5)}</button>`;
  const gap = t.wbSize >= 15 ? 4 : 7;
  const items = order.map((x) => (x === 'close' ? b('close', 'Close', ICON.close) : b('minimize', 'Minimize', ICON.minimize)));
  return `<div style="display:flex;gap:${gap}px;width:60px;${order[0] === 'minimize' ? 'justify-content:flex-end;' : ''}">${items.join('')}</div>`;
}

function render() {
  const k = tokens(S.info.theme);
  const { t, c } = k;
  document.documentElement.style.setProperty('--focus', c.accent);
  const right = S.info.computer === 'Windows';
  const body = {
    Image: screenImage, 'Image ready': screenReady, 'No stick': screenNoStick, Stick: screenStick, Confirm: screenConfirm,
    Permission: screenPermission, Writing: screenProgress, Verifying: screenProgress, Done: screenDone, Problem: screenProblem
  }[S.step](k);
  const focused = document.activeElement && document.activeElement.id;
  document.getElementById('app').innerHTML = `
  <div style="position:relative;width:100vw;height:100vh;display:flex;flex-direction:column;box-sizing:border-box;overflow:hidden;background:${t.cBg};color:${t.cText};font-family:${t.font};font-size:13px;">
    <div data-tauri-drag-region style="display:flex;align-items:center;gap:8px;height:38px;flex-shrink:0;padding:0 12px;box-sizing:border-box;background:${t.toolBg};border-bottom:${t.toolBorder};color:${t.toolText};">
      ${right ? '<span style="width:60px"></span>' : windowButtons(k, ['close', 'minimize'])}
      <div data-tauri-drag-region aria-hidden="true" style="flex-grow:1;height:11px;margin:0 8px;background:${t.stripes};"></div>
      <span data-tauri-drag-region style="font-weight:600;">Ferrix USB Maker</span>
      <div data-tauri-drag-region aria-hidden="true" style="flex-grow:1;height:11px;margin:0 8px;background:${t.stripes};"></div>
      ${right ? windowButtons(k, ['minimize', 'close']) : '<span style="width:60px"></span>'}
    </div>
    <main style="display:flex;flex-direction:column;flex-grow:1;min-height:0;padding:16px 26px 0;box-sizing:border-box;gap:14px;">
      <div style="display:flex;align-items:center;gap:12px;flex-shrink:0;">
        ${mark(k, 38)}
        <span style="display:flex;flex-direction:column;gap:1px;">
          <h1 style="font-size:16px;font-weight:600;">Ferrix USB Maker</h1>
          <span style="font-size:12px;color:${t.cMuted};">Puts Ferrix on a USB stick to start a PC from</span>
        </span>
        <span style="flex-grow:1"></span>
        ${stepper(k)}
      </div>
      <div id="screen" style="display:flex;flex-direction:column;gap:14px;flex-grow:1;min-height:0;overflow:hidden;">${body}</div>
      ${footer(k)}
    </main>
    ${S.stopAsk ? stopDialog(k) : ''}
  </div>`;
  if (S.step === 'Confirm') {
    const input = document.getElementById('usb-confirm');
    if (input && (focused === 'usb-confirm' || !focused)) {
      input.focus();
      input.setSelectionRange(input.value.length, input.value.length);
    }
  } else if (focused) {
    const el = document.getElementById(focused);
    if (el) el.focus();
  }
}

// Progress arrives several times a second: update the numbers in place so
// the spinners keep turning.
function renderProgress() {
  const screen = { permission: 'Permission', preparing: 'Writing', writing: 'Writing', verifying: 'Verifying', ejecting: 'Verifying' }[S.stage];
  const pct = document.getElementById('pct');
  if (S.step !== screen || !pct) {
    S.step = screen;
    render();
    return;
  }
  const { pct: p, line } = progressNumbers();
  pct.textContent = p + '%';
  document.getElementById('pline').textContent = line;
  document.getElementById('fill').style.width = p + '%';
  document.getElementById('bar').setAttribute('aria-valuenow', p);
}

// ---------------------------------------------------------------- actions
function go(step) {
  S.step = step;
  S.stopAsk = false;
  render();
  if (['No stick', 'Stick', 'Confirm'].includes(step)) refreshDisks();
}

async function useImage(path) {
  if (!path || S.writing) return;
  S.checking = true;
  S.imageError = null;
  render();
  try {
    S.image = await api.invoke('inspect_image', { path });
    S.checking = false;
    go('Image ready');
    announce('Image: ' + S.image.fileName);
  } catch (e) {
    S.checking = false;
    S.image = null;
    S.imageError = typeof e === 'object' && e ? e : { message: String(e) };
    go('Image');
  }
}

let refreshing = false;
async function refreshDisks() {
  if (refreshing) return;
  refreshing = true;
  try {
    const before = chosen();
    S.disks = await api.invoke('list_disks');
    const now = chosen();
    if (S.step === 'Confirm' && before && (!now || now.fingerprint !== before.fingerprint)) {
      S.sel = now && now.fingerprint === before.fingerprint ? S.sel : null;
      S.typed = '';
      S.notice = !now ? `“${before.name}” was unplugged. Choose the stick again.` : `“${before.name}” changed. Check it and choose it again.`;
      go(S.disks.length ? 'Stick' : 'No stick');
      return;
    }
    if (S.sel && !now) S.sel = null;
    if (S.step === 'No stick' && S.disks.length) return go('Stick');
    if (S.step === 'Stick' && !S.disks.length) return go('No stick');
    if (S.step === 'Stick' && !S.sel) {
      const usable = S.disks.filter((d) => assess(d).ok);
      if (usable.length === 1) S.sel = usable[0].id;
    }
    if (S.step === 'Stick' || S.step === 'No stick') render();
  } catch (e) {
    console.error(e);
  } finally {
    refreshing = false;
  }
}

async function startWrite() {
  const d = chosen();
  if (!d || S.writing) return;
  S.writing = true;
  S.stage = 'permission';
  S.progress = { done: 0, total: S.image.size, rate: 0 };
  S.failure = null;
  S.summary = null;
  go('Permission');
  try {
    await api.invoke('start_write', { job: { image: S.image.path, disk: d, typed: S.typed, allowLarge: S.allowLarge, verify: true } });
  } catch (e) {
    S.writing = false;
    S.failure = typeof e === 'object' && e ? e : { code: 'io', message: String(e) };
    go('Problem');
  }
}

function onWriteEvent(e) {
  if (e.type === 'stage') {
    S.stage = e.stage;
    if (e.stage === 'writing' || e.stage === 'verifying') S.progress = { done: 0, total: S.image ? S.image.size : 0, rate: 0 };
    renderProgress();
    if (S.step === 'Writing' || S.step === 'Verifying') document.getElementById('stages').innerHTML = stagesHtml(tokens(S.info.theme));
    announce({ permission: 'Waiting for permission', preparing: 'Getting the stick ready', writing: 'Writing', verifying: 'Checking', ejecting: 'Ejecting' }[e.stage] || '');
  } else if (e.type === 'progress') {
    S.progress = { done: e.done, total: e.total, rate: e.rate };
    renderProgress();
  } else if (e.type === 'done') {
    S.writing = false;
    S.summary = e;
    go('Done');
    announce('Ferrix is on the stick');
    autotestEnd(true, `wrote and checked ${e.bytes} bytes, sha256 ${e.sha256}`);
  } else if (e.type === 'failed') {
    S.writing = false;
    S.failure = e;
    go('Problem');
    announce(PROBLEM_TITLES[e.code] || 'Writing failed');
    autotestEnd(false, `${e.code}: ${e.message} ${e.detail || ''}`);
  }
}

const ACT = {
  choose: async () => {
    const path = await api.chooseFile();
    if (path) useImage(typeof path === 'string' ? path : path.path);
  },
  download: () => {},
  next: () => {},
  toImage: () => go('Image'),
  toReady: () => go('Image ready'),
  toStick: () => {
    S.notice = null;
    go(S.disks.length ? 'Stick' : 'No stick');
  },
  toConfirm: () => {
    S.typed = '';
    S.notice = null;
    go('Confirm');
  },
  pick: (id) => {
    S.sel = id;
    render();
  },
  large: () => {
    S.allowLarge = !S.allowLarge;
    const d = chosen();
    if (d && !assess(d).ok) S.sel = null;
    render();
  },
  showFiles: (path) => api.invoke('show_files', { path }).catch(() => {}),
  write: startWrite,
  askStop: () => {
    if (!S.writing) return go('Confirm');
    S.stopAsk = true;
    render();
  },
  keepWriting: () => {
    S.stopAsk = false;
    render();
  },
  stopNow: () => {
    S.stopAsk = false;
    api.invoke('cancel_write');
    render();
  },
  another: () => {
    S.sel = null;
    S.typed = '';
    go(S.disks.length ? 'Stick' : 'No stick');
  },
  retry: () => {
    S.typed = '';
    go(chosen() ? 'Confirm' : 'Stick');
  },
  quit: () => api.win.close(),
  close: () => {
    if (S.writing) return ACT.askStop();
    api.win.close();
  },
  minimize: () => api.win.minimize()
};

document.addEventListener('click', (e) => {
  const el = e.target.closest('[data-act]');
  if (!el || el.disabled || el.tagName === 'INPUT') return;
  const fn = ACT[el.dataset.act];
  if (fn) fn(el.dataset.arg);
});
document.addEventListener('change', (e) => {
  if (e.target.dataset && e.target.dataset.act === 'large') ACT.large();
});
document.addEventListener('input', (e) => {
  if (e.target.id !== 'usb-confirm') return;
  S.typed = e.target.value;
  const d = chosen();
  const ok = d && normName(S.typed) !== '' && normName(S.typed) === normName(d.shortName);
  const btn = document.getElementById('write-btn');
  btn.disabled = !ok;
  btn.style.opacity = ok ? 1 : 0.45;
  document.getElementById('typed-ok').style.display = ok ? 'flex' : 'none';
});
document.addEventListener('keydown', (e) => {
  if (e.key === 'Enter' && e.target.id === 'usb-confirm') {
    const btn = document.getElementById('write-btn');
    if (btn && !btn.disabled) startWrite();
  }
  if (e.key === 'Escape' && S.stopAsk) ACT.keepWriting();
});

// ---------------------------------------------------------------- autotest
// FERRIX_USB_AUTOTEST_IMAGE (with FERRIX_USB_TEST_TARGET) makes the window go
// through the whole flow by itself, then quit with the result: a check that
// the window and the engine work together.
function autotestEnd(ok, message) {
  if (S.info.autotest) api.invoke('autotest_finish', { ok, message });
}
async function autotest(image) {
  const wait = (ms) => new Promise((r) => setTimeout(r, ms));
  await wait(400);
  await useImage(image);
  if (S.step !== 'Image ready') return autotestEnd(false, 'image: ' + JSON.stringify(S.imageError));
  ACT.toStick();
  for (let i = 0; i < 20 && !S.disks.some((d) => d.test); i++) {
    await refreshDisks();
    await wait(250);
  }
  const target = S.disks.find((d) => d.test);
  if (!target) return autotestEnd(false, 'no test target listed');
  ACT.pick(target.id);
  ACT.toConfirm();
  const input = document.getElementById('usb-confirm');
  input.value = target.shortName;
  input.dispatchEvent(new Event('input', { bubbles: true }));
  await wait(200);
  document.getElementById('write-btn').click();
}

// ---------------------------------------------------------------- start
(async function start() {
  try {
    S.info = { ...S.info, ...(await api.invoke('app_info')) };
  } catch (e) {
    console.error(e);
  }
  render();
  api.listen('usb-write', onWriteEvent);
  if (T) {
    T.event.listen('tauri://drag-enter', () => {
      if (S.step === 'Image' || S.step === 'Image ready') {
        S.dragOver = true;
        render();
      }
    });
    T.event.listen('tauri://drag-leave', () => {
      S.dragOver = false;
      render();
    });
    T.event.listen('tauri://drag-drop', (e) => {
      S.dragOver = false;
      const p = e.payload && e.payload.paths && e.payload.paths[0];
      if (p && (S.step === 'Image' || S.step === 'Image ready')) useImage(p);
      else render();
    });
    api.win.onCloseRequested((event) => {
      if (S.writing) {
        event.preventDefault();
        ACT.askStop();
      }
    });
  }
  setInterval(() => {
    if (['No stick', 'Stick', 'Confirm'].includes(S.step)) refreshDisks();
  }, 1500);
  if (S.info.autotest) autotest(S.info.autotest);
})();
