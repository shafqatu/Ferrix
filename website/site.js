// Ferrix's website: the looks and screenshots on the home page, and the
// download page drawn from the release data website/build.py puts in each page.
(() => {
  const $ = (s, el = document) => el.querySelector(s);
  const $$ = (s, el = document) => [...el.querySelectorAll(s)];
  const esc = s => String(s ?? '').replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
  const data = (() => { try { return JSON.parse($('#release-data')?.textContent || 'null'); } catch { return null; } })();
  const rel = data && data.release;
  const repo = (data && data.repoUrl) || 'https://github.com/shafqatu/Ferrix';

  const mb = n => n >= 1e9 ? (n / 1e9).toFixed(n >= 1e10 ? 1 : 2).replace(/\.?0+$/, '') + ' GB' : Math.max(1, Math.round(n / 1e6)) + ' MB';
  const day = iso => { const d = new Date(iso); return isNaN(d) ? '' : d.toLocaleDateString('en-GB', { day: 'numeric', month: 'long', year: 'numeric' }); };

  // Icons follow the light or dark style, as Ferrix's own do (Frosted by
  // day, Glass at night); on the always-dark bands they're Glass's.
  const night = matchMedia('(prefers-color-scheme: dark)');
  const icons = () => $$('img[data-icon]').forEach(img => {
    const dark = night.matches || !!img.closest('.dark, .blue');
    img.src = `img/${dark ? 'icons-night' : 'icons'}/${img.dataset.icon}.svg`;
  });
  icons();
  night.addEventListener?.('change', icons);

  // The pill in the hero says whether a release is out.
  const pill = $('[data-pill]');
  if (pill && rel) {
    pill.textContent = `${rel.name} is out`;
    pill.title = `Released ${day(rel.published)}`;
    pill.classList.add('out');
  }

  // Six looks: the band takes the look's backdrop and shows an app in it.
  const looks = {
    frosted: ['office', 'Ferrix Office in Frosted', 'Ferrix Office’s home page in the Frosted look', '<b>Frosted:</b> soft white glass over a photograph. Where everyone starts.'],
    glass: ['weather', 'Ferrix Weather in Glass', 'Ferrix Weather in the Glass look: today’s rain, a 24-hour chart and the wind', '<b>Glass:</b> charcoal glass with light text, for evenings or every day.'],
    gel: ['files', 'Files in Gel', 'Files in the Gel look: the home folder on a blue sky', '<b>Gel:</b> glossy and bright, on a deep blue sky.'],
    unix: ['calendar', 'Calendar in Unix Classic', 'Ferrix Calendar’s week in the Unix Classic look', '<b>Unix Classic:</b> bevelled panels and pinstripes, after the workstations of the nineties.'],
    gray: ['lockers', 'Lockers in Gray Classic', 'Lockers making a new Linux box, in the Gray Classic look', '<b>Gray Classic:</b> crisp grey bevels on lilac stripes, after the desktops of the nineties.'],
    mono: ['passwords', 'Passwords in Mono', 'Passwords asking for the login password, in the one-bit Mono look', '<b>Mono:</b> one bit. Black, white and a checker, like the very first desktops.'],
  };
  const lookBand = $('#looks');
  if (lookBand) {
    for (const k in looks) { const i = new Image(); i.src = `img/shot-${looks[k][0]}.webp`; }
    $$('.picks button', lookBand).forEach(b => b.addEventListener('click', () => {
      const [shot, cap, alt, desc] = looks[b.dataset.look];
      lookBand.dataset.look = b.dataset.look;
      $$('.picks button', lookBand).forEach(o => o.setAttribute('aria-pressed', String(o === b)));
      const img = $('[data-stage]', lookBand);
      img.src = `img/shot-${shot}.webp`; img.alt = alt;
      $('[data-cap]', lookBand).textContent = cap;
      $('[data-desc]', lookBand).innerHTML = desc;
    }));
  }

  // Take a look around: tabs over one screenshot.
  const tours = {
    help: ['Ferrix Help', 'Ask in your own words, such as “text too small” or “printer”, or take the tour: five small things in about a minute, and you do the clicking.', 'Ferrix Help: the professor holding a book beside “What would you like to do?” and eight topics'],
    apps: ['All apps', 'Press Super to search apps, settings and files, or look through everything that came with Ferrix.', 'The launcher: a search field over a grid of Ferrix’s apps, on the lake wallpaper'],
    pictures: ['Ferrix Pictures', 'Every common kind of picture, iPhone HEIC and camera raw included. Light, colour, crop and twelve looks, with no AI and no network.', 'Ferrix Pictures showing a lake photograph, with a strip of pictures below'],
    network: ['Network Monitor', 'Which app talks to which country, now, today or this month. What it records stays on this computer for 30 days.', 'Network Monitor: three apps on the left, and lines on a dotted world map to the United States, Norway and Austria'],
    whiteboard: ['Whiteboard', 'Draw by hand, or type a Mermaid diagram and watch it appear, linked to its text.', 'Whiteboard: a hand-drawn mind map about the Ferrix desktop beside the Mermaid text it comes from'],
  };
  const tabs = $$('[role=tab][data-shot]');
  const pick = (t, focus) => {
    tabs.forEach(o => { const on = o === t; o.setAttribute('aria-selected', String(on)); o.tabIndex = on ? 0 : -1; });
    const [title, text, alt] = tours[t.dataset.shot];
    const img = $('[data-tour-img]');
    img.src = `img/shot-${t.dataset.shot}.webp`; img.alt = alt;
    $('[data-tour-title]').textContent = title;
    $('[data-tour-text]').textContent = text;
    $('#tour-panel').setAttribute('aria-labelledby', t.id);
    if (focus) t.focus();
  };
  tabs.forEach((t, i) => {
    t.addEventListener('click', () => pick(t));
    t.addEventListener('keydown', e => {
      const n = e.key === 'ArrowRight' ? 1 : e.key === 'ArrowLeft' ? -1 : 0;
      if (n) { e.preventDefault(); pick(tabs[(i + n + tabs.length) % tabs.length], true); }
    });
  });

  // ---- The download page
  const dl = $('#dl');
  if (!dl) return;
  const status = $('[data-status]');
  const arrow = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M12 4v11m0 0 4.5-4.5M12 15l-4.5-4.5M5 20h14"/></svg>';
  const chip = '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="6" y="6" width="12" height="12" rx="2"/><path d="M9 2v4m6-4v4M9 18v4m6-4v4M2 9h4m-4 6h4m12-6h4m-4 6h4"/></svg>';

  if (!rel) {
    dl.innerHTML = `<div class="wait">
      <picture><source srcset="img/professor-wait-still.webp" media="(prefers-reduced-motion: reduce)"><img src="img/professor-wait.webp" width="360" height="360" alt="The professor, waiting"></picture>
      <div class="txt">
        <h2>The first beta isn’t out yet</h2>
        <p class="muted">Ferrix and Ferrix USB Maker will be here as soon as the first public release is. To hear when, watch the project on GitHub: <b>Watch › Custom › Releases</b>.</p>
        <p class="muted">Can’t wait? Build Ferrix yourself on a Mac with Apple Silicon, from the guide in the repository.</p>
        <div class="btns"><a class="btn primary" href="${esc(repo)}">Watch on GitHub</a><a class="btn plain" href="${esc(repo)}/blob/main/docs/building.md">Build it yourself</a></div>
      </div></div>`;
    return;
  }

  status.textContent = `${rel.name}, released ${day(rel.published)}.` + (rel.stage === 'beta' ? ' A beta: things will break, so keep copies of your important files.' : rel.stage === 'rc' ? ' A release candidate: almost finished.' : '');

  // Which computer is this? userAgentData tells ARM apart on Chromium; the
  // rest is the user agent. Phones and tablets get no suggestion.
  const ua = navigator.userAgent;
  const plat = (navigator.userAgentData && navigator.userAgentData.platform) || navigator.platform || '';
  const mobile = /Android|iPhone|iPad|iPod/i.test(ua) || (navigator.userAgentData && navigator.userAgentData.mobile);
  const here = { os: '', arm: /arm|aarch64/i.test(plat + ' ' + ua) && !/Mac/i.test(plat) };
  if (!mobile) here.os = /Win/i.test(plat + ua) ? 'windows' : /Mac/i.test(plat) ? 'macos' : /Linux|X11|CrOS/i.test(plat + ua) ? 'linux' : '';

  const systems = {
    'macos-universal': ['macOS', 'Apple Silicon and Intel'],
    'windows-x64': ['Windows', 'Intel and AMD (x64)'],
    'windows-arm64': ['Windows on ARM', 'Snapdragon and other ARM PCs'],
    'linux-x86_64': ['Linux', 'Intel and AMD (x86-64)'],
    'linux-aarch64': ['Linux on ARM', 'arm64'],
  };
  const kinds = { dmg: 'Disk image', 'app.zip': 'App in a zip', setup: 'Installer', exe: 'Portable, nothing installed', AppImage: 'AppImage', deb: 'Debian or Ubuntu package' };
  const mainKind = { macos: 'dmg', windows: 'setup', linux: 'AppImage' };
  const bestSystem = () => here.os === 'macos' ? 'macos-universal' : here.os === 'windows' ? (here.arm ? 'windows-arm64' : 'windows-x64') : here.os === 'linux' ? (here.arm ? 'linux-aarch64' : 'linux-x86_64') : '';

  const render = () => {
    const um = rel.usbMaker || { files: [] };
    const best = bestSystem();
    const order = Object.keys(systems).filter(s => um.files.some(f => f.system === s)).sort((a, b) => (b === best) - (a === best));
    const mainOf = s => um.files.find(f => f.system === s && f.kind === mainKind[s.split('-')[0]]) || um.files.find(f => f.system === s);
    const umCards = order.map(s => {
      const f = mainOf(s);
      return `<a class="choice${s === best ? ' best' : ''}" href="${esc(f.url)}">${arrow}<b>${esc(systems[s][0])}</b><span>${esc(systems[s][1])} · ${esc(kinds[f.kind] || f.kind)} · ${mb(f.size)}</span>${s === best ? '<em>This computer</em>' : ''}</a>`;
    }).join('');
    const also = { dmg: 'disk image', 'app.zip': 'app in a zip', setup: 'installer', exe: 'portable, nothing installed', AppImage: 'AppImage', deb: 'Debian or Ubuntu package' };
    const sysOrder = Object.keys(systems);
    const others = um.files.filter(f => !order.some(s => mainOf(s) === f)).sort((a, b) => sysOrder.indexOf(a.system) - sysOrder.indexOf(b.system));
    const umStep = um.files.length ? `<div class="step"><span class="n">1</span><h2>Get Ferrix USB Maker</h2><div class="body">
        <p class="muted">It writes Ferrix to a USB stick. It downloads the right Ferrix for you and checks both signatures before it erases anything.${um.version ? ` Version ${esc(um.version)}.` : ''}</p>
        <div class="choices">${umCards}</div>
        ${mobile ? '<div class="note"><span>Open this page on the computer you’ll make the stick with.</span></div>' : ''}
        ${others.length ? `<p class="small muted">Also: ${others.map(f => `<a href="${esc(f.url)}">${esc(systems[f.system]?.[0] || f.system)}: ${esc(also[f.kind] || f.kind)}</a> (${mb(f.size)})`).join(' · ')}</p>` : ''}
      </div></div>` : '';

    const archNames = { 'x86-64': ['PCs', 'Intel and AMD (x86-64): most desktops and laptops'], arm64: ['ARM computers', 'arm64, starting with UEFI'] };
    const images = [...(rel.images || [])].sort((a, b) => (b.arch === 'x86-64') - (a.arch === 'x86-64'));
    const imgCards = images.map(im => {
      const [title, sub] = archNames[im.arch] || [im.arch, ''];
      const one = im.files.length === 1;
      const size = im.files.reduce((n, f) => n + f.size, 0);
      const href = one ? im.files[0].url : '#files';
      return `<a class="choice${im.arch === 'x86-64' ? ' best' : ''}" href="${esc(href)}">${chip}<b>${esc(title)}</b><span>${esc(sub)} · ${mb(size)} download${im.raw ? `, ${mb(im.raw)} on the stick` : ''}${one ? '' : ` · in ${im.files.length} parts`}</span>${im.arch === 'x86-64' ? '<em>Most people</em>' : ''}</a>`;
    }).join('');
    const imgStep = `<div class="step"><span class="n">${umStep ? 2 : 1}</span><h2>Ferrix for your computer</h2><div class="body">
        <p class="muted">${umStep ? 'USB Maker offers it, so you can skip this step. To download it yourself:' : 'Write it to a USB stick with a tool you trust:'}</p>
        <div class="choices">${imgCards}</div>
        ${images.some(im => im.files.length > 1) ? '<div class="note"><span>GitHub takes files up to 2 GB, so a larger image comes in numbered parts. Put them in one folder: USB Maker joins them as it writes.</span></div>' : ''}
      </div></div>`;

    const startStep = `<div class="step"><span class="n">${umStep ? 3 : 2}</span><h2>Start from the stick</h2><div class="body">
        <ol class="steps plain">
          <li><h3>Open the start-up menu</h3><p>Plug the stick in, and as the PC starts press <kbd>F12</kbd> (Dell, Lenovo), <kbd>F11</kbd> (MSI), <kbd>F8</kbd> (ASUS), or <kbd>F9</kbd> or <kbd>Esc</kbd> (HP).</p></li>
          <li><h3>Choose the stick</h3><p>If it’s listed twice, the entry that says UEFI. Ferrix’s own menu shows for a few seconds, then Ferrix starts.</p></li>
          <li><h3>Secure Boot?</h3><p>The first time, a blue screen asks once to trust Ferrix’s key, which is on the stick.</p></li>
        </ol>
        <div class="note"><span>On Windows, if it offers to format the stick, choose <b>Cancel</b>: Windows can’t read Ferrix’s partitions. To install, open <b>Install Ferrix</b> on Ferrix’s desktop.</span></div>
      </div></div>`;

    // Ferrix for Mac: Ferrix in a window on Apple silicon. Signed ad hoc, as
    // USB Maker is, so the first open needs Open Anyway.
    const mac = rel.mac;
    const onMac = here.os === 'macos';
    const laptop = '<svg viewBox="0 0 24 24" width="24" height="24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><rect x="5" y="5" width="14" height="10" rx="1.5"/><path d="M2.5 19h19M4 19l1.2-4h13.6l1.2 4"/></svg>';
    const macStep = mac ? `<div class="step" id="mac"><span class="n">${laptop}</span><h2>${onMac ? 'Run Ferrix as an app on this Mac' : 'Or run Ferrix as an app on a Mac'}</h2><div class="body">
        <p class="muted">Ferrix for Mac runs Ferrix in a window: no USB stick, and nothing on your Mac is changed. It downloads Ferrix the first time it opens, checks both signatures, and is ready in about a minute. For Macs with Apple silicon (M1 or newer) and macOS 14 or newer.</p>
        <div class="choices"><a class="choice${onMac ? ' best' : ''}" href="${esc(mac.url)}">${arrow}<b>Ferrix for Mac</b><span>Apple silicon · App in a zip · ${mb(mac.size)}</span>${onMac ? '<em>This Mac</em>' : ''}</a></div>
        <ol class="steps plain">
          <li><h3>Move it to Applications</h3><p>Open the zip, then drag <b>Ferrix</b> into your Applications folder.</p></li>
          <li><h3>Open it, then choose Done</h3><p>The first time, macOS says it can’t check Ferrix, because Ferrix isn’t notarised by Apple. Choose <b>Done</b>.</p></li>
          <li><h3>Open Anyway</h3><p>In <b>System Settings › Privacy &amp; Security</b>, scroll down to the line about Ferrix and choose <b>Open Anyway</b>, then enter your Mac’s password. macOS asks only this once.</p></li>
        </ol>
        <div class="note"><span>On a Mac with an Intel processor, Ferrix for Mac can’t run: use USB Maker to make a stick for a PC instead.</span></div>
      </div></div>` : '';
    $$('[data-mac-faq]').forEach(el => { el.hidden = !mac; });

    const rows = (rel.files || []).map(f => `<tr><td><a href="${esc(f.url)}"><code>${esc(f.name)}</code></a></td><td class="n">${mb(f.size)}</td></tr>`).join('');
    const files = `<details id="files"><summary>Every file in ${esc(rel.name)}</summary><div style="max-width:none">
        <div class="files"><table><thead><tr><th scope="col">File</th><th scope="col" class="n">Size</th></tr></thead><tbody>${rows}</tbody></table></div>
        <p class="small"><a href="${esc(rel.url)}">The release on GitHub</a>, with its notes · <a href="#check">checking the files</a></p>
      </div></details>`;

    dl.innerHTML = onMac ? macStep + umStep + imgStep + startStep + files : umStep + imgStep + startStep + macStep + files;
  };
  render();
  // A closer look at the processor, where the browser offers one.
  navigator.userAgentData?.getHighEntropyValues?.(['architecture']).then(v => {
    const arm = v.architecture === 'arm';
    if (arm !== here.arm && here.os !== 'macos') { here.arm = arm; render(); }
  }).catch(() => {});
  const openFiles = () => { if (location.hash === '#files') $('#files')?.setAttribute('open', ''); };
  openFiles();
  addEventListener('hashchange', openFiles);
})();
