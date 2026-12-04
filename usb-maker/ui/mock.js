// A stand-in for the Rust engine, used only when ui/index.html is opened in
// an ordinary browser (to look at the window and its themes). In the app,
// window.__TAURI__ exists and this does nothing.
//
//   index.html?theme=Gel&computer=Windows&go=Confirm   (go=Secure%20Boot: the guide after Done)
'use strict';
(function () {
  if (window.__TAURI__) return;
  const q = new URLSearchParams(location.search);
  const listeners = {};
  const emit = (name, payload) => (listeners[name] || []).forEach((cb) => cb(payload));
  const GB = 1e9;
  const now = Math.floor(Date.now() / 1000);
  const computer = q.get('computer') || 'macOS';
  const ids = {
    macOS: [['disk4', 'disk4', 'disk4'], ['disk5', 'disk5', 'disk5'], ['disk6', 'disk6', 'disk6'], ['disk7', 'disk7', 'disk7']],
    Windows: [['2', 'Disk 2', 'Disk 2 · E:'], ['3', 'Disk 3', 'Disk 3'], ['4', 'Disk 4', 'Disk 4'], ['5', 'Disk 5', 'Disk 5 · G:']],
    Linux: [['sdb', 'sdb', '/dev/sdb'], ['sdc', 'sdc', '/dev/sdc'], ['mmcblk0', 'mmcblk0', '/dev/mmcblk0'], ['sdd', 'sdd', '/dev/sdd']]
  }[computer];
  const mount = (letter, unix) => (computer === 'Windows' ? letter + '\\' : unix);
  const disks = q.get('nostick') ? [] : [
    { name: 'USB DISK 3.0', size: 31.0 * GB, bus: 'USB', volumes: [{ device: 'p1', label: 'BACKUP', fs: 'FAT32', size: 31 * GB, used: 9.8 * GB, mount: mount('E:', '/Volumes/BACKUP') }] },
    { name: 'Flash Disk', size: 15.5 * GB, bus: 'USB', volumes: [] },
    { name: 'SD card', size: 0.98 * GB, bus: 'SD card', volumes: [] },
    { name: 'Backup Drive', size: 2000 * GB, bus: 'USB', volumes: [{ device: 'p4', label: 'Backups', fs: 'exFAT', size: 2000 * GB, used: 1200 * GB, mount: mount('G:', '/Volumes/Backups') }] }
  ].map((d, i) => ({ ...d, id: ids[i][0], shortName: ids[i][1], displayId: ids[i][2], fingerprint: 'mock' + i, test: false }));
  const image = {
    path: '/Users/alex/ferrix/out/x86-64-hardware/ferrix_0.0.1.raw', fileName: 'ferrix_0.0.1.raw', compression: 'none',
    fileSize: 5097881600, size: 5097881600, built: now - 7200, ferrix: true, arch: 'x86_64', incomplete: !!q.get('incomplete'),
    gpt: { sectorSize: 512, diskBytes: q.get('incomplete') ? 5097881600 * 2 : 5097881600, partitions: [] },
    newerBuild: q.get('older') ? { path: '/Users/alex/ferrix/out/x86-64/ferrix_0.0.1.raw', built: now - 600 } : null
  };
  let timer = null;
  let cancelled = false;
  const holdArg = q.get('hold');
  const hold = holdArg ? { stage: holdArg.startsWith('v') ? 'verifying' : 'writing', at: parseFloat(holdArg.replace(/^v/, '')) } : null;
  function play(job) {
    const total = image.size;
    const steps = [['stage', 'permission', 1200], ['stage', 'preparing', 500], ['stage', 'writing', 0]];
    let t = 0;
    cancelled = false;
    steps.forEach(([type, stage, wait]) => { t += wait; setTimeout(() => !cancelled && emit('usb-write', { type, stage }), t); });
    let done = 0;
    let stage = 'writing';
    setTimeout(() => {
      timer = setInterval(() => {
        if (cancelled) {
          clearInterval(timer);
          return emit('usb-write', stage === 'verifying'
            ? { type: 'done', sha256: 'f'.repeat(64), bytes: total, verified: false, diskName: job.disk.name }
            : { type: 'failed', code: 'cancelled', message: 'Writing was stopped. The stick won’t start a PC until it’s written again.' });
        }
        done = Math.min(total, done + (stage === 'writing' ? 0.12 : 0.3) * GB);
        emit('usb-write', { type: 'progress', stage, done, total, rate: stage === 'writing' ? 38e6 : 92e6 });
        // ?hold=0.64 stops writing at 64%; ?hold=v0.4 stops checking at 40%.
        if (hold && stage === hold.stage && done / total >= hold.at) return clearInterval(timer);
        if (done >= total) {
          if (stage === 'writing') {
            stage = 'verifying';
            done = 0;
            emit('usb-write', { type: 'stage', stage });
          } else {
            clearInterval(timer);
            emit('usb-write', { type: 'stage', stage: 'ejecting' });
            setTimeout(() => emit('usb-write', q.get('fail')
              ? { type: 'failed', code: 'mismatch', message: 'At 1.2 GB, what was read back differs from what was written. The stick may be worn out, or a fake that reports more space than it has.', detail: 'first difference in the 4 MiB block at byte 1182793728 (block 282)', offset: 1182793728 }
              : { type: 'done', sha256: '4e1f9a075c2d18b37a0c3f1e9b2d4c6a8e0f1a2b3c4d5e6f70a9e63bdc21e7f44'.slice(0, 64), bytes: total, verified: true, diskName: job.disk.name }), 600);
          }
        }
      }, 120);
    }, t + 200);
  }
  window.FerrixMock = {
    invoke: async (cmd, args) => {
      switch (cmd) {
        case 'app_info': return { version: '0.1.0', computer, theme: q.get('theme') || 'Frosted', releases: false, autotest: null };
        case 'inspect_image': return image;
        case 'list_disks': return disks;
        case 'start_write': play(args.job); return null;
        case 'cancel_write': cancelled = true; return null;
        default: return null;
      }
    },
    listen: (name, cb) => { (listeners[name] = listeners[name] || []).push(cb); },
    chooseFile: async () => image.path,
    win: { close: () => {}, minimize: () => {} }
  };

  // ?go=Screen walks there through the real buttons.
  const go = q.get('go');
  if (!go) return;
  const click = (act) => { const el = document.querySelector(`[data-act="${act}"]`); if (el) el.click(); };
  const wait = (ms) => new Promise((r) => setTimeout(r, ms));
  window.addEventListener('load', async () => {
    await wait(300);
    if (go === 'Image') return;
    click('choose');
    await wait(300);
    if (go === 'Image ready') return;
    click('toStick');
    await wait(400);
    if (go === 'Stick' || go === 'No stick') return;
    click('pick');
    click('toConfirm');
    await wait(200);
    const input = document.getElementById('usb-confirm');
    const typed = q.get('typed');
    input.value = typed === null ? input.parentElement.parentElement.querySelector('label span').textContent : typed;
    input.dispatchEvent(new Event('input', { bubbles: true }));
    if (go === 'Confirm') return;
    click('write');
    const until = { Permission: 300, Writing: 4500, Verifying: 7000, Done: 17000, 'Secure Boot': 17000, Problem: 17000 }[go] || 0;
    await wait(until);
    if (go === 'Secure Boot') click('sbGuide');
  });
})();
