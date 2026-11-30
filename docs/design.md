# Ferrix design

Ferrix is a Debian-based Linux distribution for people who care about privacy and security but don't want to become Linux experts. It runs on arm64 and x86_64.

This document records the decisions made during the design phase (November 2026). The clickable mockup of everything described here lives in a private Claude design canvas called "Desktop mockup".

## Principles

Every decision is tested against these rules:

1. **Safe without knowledge.** Security never depends on the user choosing correctly.
2. **Plain words.** Prompts say who wants to do what, and what happens if you say no.
3. **Few interruptions.** Ask only when it matters, and remember the answer.
4. **Depth on demand.** Experts can see everything in Security Center; nobody has to.
5. **Terminal never required.** Every task can be done in the interface.
6. **Familiar first.** Layouts and shortcuts people already know from Windows and macOS.

## Audience

- **Main audience:** security-minded non-experts.
- **Also served:**
  - Everyday Windows and macOS switchers.
  - Security experts, through the Strict level.
  - Engineers and developers, through Developer setup.
- **Out of scope for now:** organizations and managed fleets.

## Platform

| Area | Decision |
|---|---|
| Base | Debian 13 "trixie" |
| Architectures | arm64 and x86_64 from day one |
| Image builder | mkosi |
| Kernel and graphics | Newer kernel and Mesa than Debian stable, shipped from our repo |
| Packages | deb natively. rpm through a Fedora container. Desktop apps through Flatpak |

## Updates: a sealed, image-based system

- **Sealed system:** `/usr` is read-only and verified with dm-verity at every boot.
- **A/B updates:** with systemd-sysupdate, each update goes into the spare slot and takes over on restart. If the new version fails to start twice, the machine falls back to the previous one automatically.
- **Secure Boot:** uses our own key, which the user enrolls once at install through MOK.
- **Channels:** Beta and Stable. A weekly build, plus emergency rebuilds within about a day of a critical Debian security fix.
- **System extensions (sysext):** signed add-ons such as the NVIDIA driver and the EDA pack. The system loads only extensions signed by Ferrix or by a key the user registered.
- **No unlock switch.** Power users extend the system with their own signed extensions.

## Security

### Always on

- Sealed, verified system.
- Full-disk encryption (LUKS2), with the recovery key shown during setup.
- All incoming connections blocked; nothing listens by default.
- Zero telemetry. The update check is the only automatic connection, and Security Center lists it.
- Wi-Fi MAC address randomized per network. Location off until an app asks.
- A "Block all network" switch in Quick settings.
- Flatpak sandbox, with permissions shown in plain words.
- Camera, microphone and screen recording each need permission, and a top-bar light shows while they're in use.
- Container apps (.deb and .rpm) see only "Linux files" and the folders the user shares.
- No root account; admin actions ask for a password.
- "Reset this computer": wipes data and keeps the system.

### Standard and Strict

| | Standard (default) | Strict |
|---|---|---|
| Disk unlock | TPM2, bound to our signed system, then login | TPM2 + PIN at every start |
| Outgoing traffic | Store apps allowed; unknown apps asked about once | Every app asked about on its first connection |
| New networks | Public; trusted only when something needs it | Public; local discovery off |
| Encrypted DNS | When the network allows | Always |
| USB | Allowed while unlocked, except new keyboards and network adapters, which ask. Blocked while locked | Every new device asks |
| Screen lock | 5 minutes, and on lid close | 2 minutes; a non-admin daily account is suggested |

### Tools

The underlying tools are:
- nftables
- OpenSnitch: per-app outgoing firewall
- USBGuard
- AppArmor
- systemd-cryptenroll: TPM2 unlocking
- dm-verity
- systemd-resolved: encrypted DNS
- Flatpak portals

All prompts and Security Center are Ferrix's own apps. Privileged actions go through small system services over D-Bus and polkit; the desktop never runs as root.

### Post-quantum cryptography

| Area | Plan |
|---|---|
| TLS | Hybrid X25519 + ML-KEM-768 by default. Debian 13 ships OpenSSL 3.5; require 3.5.6 or later, which fixes group negotiation |
| SSH | Hybrid post-quantum key exchange (default in Debian 13's OpenSSH) |
| VPN | WireGuard + Rosenpass as an optional add-on |
| Ferrix images, add-ons and AI models | Dual signatures, Ed25519 + ML-DSA (SLH-DSA for root keys); the updater requires both |
| Third-party repos (Debian, Flathub) | Their signatures stay classical; transport over post-quantum TLS |
| Disk encryption | AES-256, already quantum-resistant |
| Secure Boot and TPM | Classical until firmware supports post-quantum |

## Apps

| Source | Default | Notes |
|---|---|---|
| Flathub, verified publishers | On | Sandboxed, updates in the background |
| Flathub, community apps | Off (switch) | Labelled "Community" |
| Debian "Linux apps" | On | Run in a managed Debian container (Distrobox); labelled "Less isolated" |
| Ferrix system add-ons | On | Signed sysexts |
| Fedora/rpm container | Off | Turned on by Developer setup |
| Snap | Not supported | |

- **Duplicates:** when an app exists in two sources, the Flatpak version wins.
- **Labels:** proprietary apps are shown with a label.
- **Risky permissions:** an app that asks for full file access or all devices gets a warning before install, and "Don't install" is the default button.
- **Reviews:** read from ODRS; writing is opt-in.
- **Store app:** our own Qt/QML front end on libflatpak and AppStream.
- **Drag-to-install:** opening a .deb shows an install window. Drag the app onto Apps, or press Install. Dropping a .deb on the dock also works. Dragging an app onto the Trash removes it, together with its container.

## Desktop

| Area | Decision |
|---|---|
| Compositor | Wayfire, driven only through standard Wayland protocols so it can be swapped |
| Shell | Our own, in Qt 6 / QML (starting from Quickshell) |
| Login | greetd with our own greeter |
| Layout | Top bar plus dock. App menus stay inside windows; the top bar shows the app name with that app's actions |
| Top bar | Left: launcher, overview, app name. Right: AI, security shield, quick settings, clock |
| Look | Blue accent (#2563EB), light theme, Inter, subtle corners, window buttons on the left, the dock hides when a window covers it |
| Themes | Frosted (default), Glass, Gel, Unix Classic, Gray Classic, Mono. Our own names and artwork, never Apple's names or trade dress |

**Adaptive graphics:** a Rust hardware probe runs without admin rights and reads:
- the GPU, its driver and render type
- whether it's running in a VM
- each display's EDID
- RAM and power state
- a short blur benchmark

A plain-text rules file maps those facts to an effects level (Full, Balanced or Basic), plus display scale, refresh rate, video decoding and driver offers. The level is re-checked on battery, on monitor hotplug and when frames drop. A user override always wins, and repeated session crashes fall back to safe graphics.

**Windows:**
- Drag a window by its title area. Edges and corners snap it, with a live preview.
- Snap layouts appear when you hover the maximize button.
- The overview opens with Super+Tab, a three-finger swipe or a hot corner. It supports multiple desktops, and windows can be dragged between them.
- Windows animate when they open, close and minimize.

**Dock:**
- Icons magnify under the pointer and show their name.
- Apps bounce when they launch.
- The Trash in the dock accepts apps to uninstall.

**Boot to desktop:**
1. Plymouth splash, then the greeter, then the desktop, with no flicker.
2. On first start, Welcome walks through eight steps: welcome, security level, setup (everyday or development, plus the EDA pack), AI assistant, look, privacy, recovery key, and a summary.
3. The lock screen shows only a notification count.

**Polish backlog:**
- Day/night wallpapers, spring-loaded folders, Quick Look.
- Dock badges, progress on dock icons, dock context menus.
- Optional sounds, a motion system, full keyboard navigation.
- Screenshot and recording, clipboard history, emoji picker, Night Light.

## AI assistant

- **Local only in v1.** A llama.cpp service runs sandboxed with no network: a private network namespace, so the kernel enforces it.
- **Sees only what it's handed:** the user decides whether that includes selected text, dropped files or approved screenshots. It never reads anything in the background.
- **Suggests, never acts.** Every change needs the user's click, so prompt injection can't run anything.
- **Model files are data.** Only GGUF or safetensors (never pickle), signed by Ferrix and downloaded from the Ferrix mirror.
- **Visible:** a top-bar light shows while it works, and Security Center keeps a log of what it was given.
- **History** is local, encrypted, and deleted after 30 days, or on request.
- **When it's chosen:** at first start in Welcome, off by default. Later from the top-bar AI button: enable, download, switch or delete models.
- **Hardware-matched model tiers.** The final list is chosen at build time, preferring Apache-2.0 or MIT licenses:
  - Small (8 GB RAM): Phi-4-mini, Granite, Qwen3 4B.
  - Medium (16 GB RAM or an 8 GB GPU): Qwen3 8B/14B, OLMo 2.
  - Large (32 GB or more): gpt-oss-20b, Mistral Small, Qwen3 30B.
- **Cloud models** are not offered in v1.

## Optional EDA pack (x86_64 only)

- **Containers:** ready-made CentOS 7 and Rocky 8/9 containers, with csh and ksh, and bash as `/bin/sh` inside them.
- **FlexNet licensing:** a setting names the main network interface `eth0`, as older FlexNet licensing expects.
- **Firewall:** only the license server is let through.

## Brand

| Item | Decision |
|---|---|
| Name | Ferrix (`ferrix` for commands and packages) |
| Logo | Solid vault door in blue steel: gunmetal frame, anodized blue door, locking bolts and rivets |
| Logo usage | The metal version for large uses (boot, login, Welcome, app icon). The flat version below about 40 px (top bar, favicon) |
| Wordmark | Sora 600, tight tracking, for the brand name only |
| UI typeface | Inter |

**Before announcing:**
- Register ferrixos.com, ferrixos.org and ferrixos.io.
- Run an official trademark search (USPTO, EUIPO, WIPO).

## Test hardware

| Machine | Tests |
|---|---|
| Apple M4 Mac (VMs) | arm64, software rendering, the Basic effects level |
| PC with NVIDIA card | Driver offer, open vs proprietary driver, Secure Boot signing |
| AMD PC | The AMD graphics path, if it has a Radeon card |
| Intel laptop | Battery, high-resolution screen, sleep and wake |

Real arm64 hardware (for example a Raspberry Pi 5) is not covered yet.

## Build roadmap

| Milestone | Goal |
|---|---|
| M0 | Build environment: Lima VM on the Mac, mkosi config, scripts |
| M1 | A minimal Ferrix image boots in QEMU (arm64 native, x86_64 emulated) and from a USB stick on the PCs |
| M2 | The hardware probe in report-only mode, run on every test machine |
| M3 | Branding: os-release, Plymouth splash, greeter (the greeter moves to M4, which brings the Qt and Wayland stack it needs) |
| M4 | Desktop shell v0: Wayfire plus a QML top bar, dock and launcher, and the login screen |
| M5 | Security baseline (nftables, OpenSnitch, USBGuard, AppArmor) and Security Center v0 |
| M6 | Image-based updates: A/B, verity, signing, rollback |
| M7 | Apps: Flatpak, the Linux apps container, store v0 |
| M8 | Welcome, AI service, polish |
| M9 | Installer, CI for both architectures, signed releases |

### Build notes

Decisions made while building, kept here so they aren't rediscovered.

- **Two kinds of image.** VM images stay small and carry no device firmware. The `hardware` profile (`mkosi/mkosi.profiles/hardware/`) adds Debian's `non-free-firmware` component, firmware for the test machines' graphics, Wi-Fi, Ethernet and audio, CPU microcode, and Wi-Fi tools (iwd for joining networks, systemd-networkd for addresses). Its firmware list is broad on purpose until the M2 hardware probe shows what is really needed.
- **Console order.** VM images use the serial port as the main console so builds can be tested headless. Hardware images put the screen last on the kernel command line, which makes it the main console, so boot messages and any emergency shell appear on the display.
- **Debian 13 minimal images** need `login`, `systemd-sysv` (poweroff, reboot, init) and `systemd-boot-tools` (bootctl) listed explicitly; they are no longer installed on every system.
- **No text first-boot wizard.** systemd-firstboot is masked, and locale (C.UTF-8), keymap (us) and timezone (UTC) are set at build time. The graphical Welcome (M8) asks the real questions.
- **QEMU on the Mac.** `scripts/run.sh` pins the disk as the first boot device and resets the firmware's saved settings whenever the image is rebuilt, because a stale boot list once sent the firmware to its own shell instead of the disk.
- **Small initrd.** By default mkosi puts every kernel module, and each module's firmware, in the initrd. That made the boot file 146 MB, and 394 MB with hardware firmware. Ferrix keeps only mkosi's default boot set plus what Debian builds as modules but a PC needs to reach its root disk: USB controllers (xhci, ehci), uas, SD-card readers and keyboards. Boot files are now about 55–80 MB. Everything else loads from the root disk.
- **USB boot test.** `scripts/run.sh <target> --usb` attaches the image to QEMU as a USB stick instead of a VM disk. A virtual disk can't show a missing USB driver; this test can.
- **Ferrix's own initrd.** `mkosi/mkosi.images/initrd/` includes mkosi's standard initrd recipe and adds Plymouth, the Ferrix theme and Ferrix's os-release, so the boot says "Booting initrd of Ferrix". It will also carry the disk-unlock prompt (M5).
- **Boot splash.** A Plymouth script theme that copies the mockup's boot screen: black, the 208 px blue-steel vault door, "Ferrix" in Sora SemiBold, a spinner, a 0.45 s fade-in. Images are rendered from `branding/*.svg` (exported from the design canvas) by `scripts/branding.sh`. The splash shows when the kernel command line has `splash`: always on the hardware profile, and in QEMU with `run.sh --gui`, which adds it through SMBIOS so the images keep their serial console for headless tests.
- **Plymouth gotchas.** Plymouth falls back to text whenever a serial console is active, so splash boots add `plymouth.ignore-serial-consoles`. It waits up to 8 s for a GPU driver before using the firmware framebuffer; Ferrix sets `DeviceTimeout=1` (0 crashes plymouthd 24). QEMU's virtual GPU stops showing the firmware's picture when Linux starts, so the initrd carries the small `virtio-gpu` driver; real PCs keep the firmware framebuffer.
- **Ferrix packages.** `packages/<name>/` holds Ferrix's own Debian packages. `scripts/build.sh` builds them into a small apt repository inside mkosi's build sandbox (`SandboxTrees=`), which every image, the initrd included, sees as an ordinary package source. mkosi's own `mkosi.packages/` folder was not reliable in mkosi 25.3: it skips indexing when the folder's timestamp doesn't change. The repository is unsigned for now; signed releases (M9) will sign it.
- **No initramfs generators.** Debian's kernel and Plymouth packages depend on initramfs-tools or dracut, which would build a second, unused initrd on every kernel install. The `ferrix-uki-initrd` package provides those dependencies instead and conflicts with both tools.

### Desktop notes (M4)

- **Pieces.** greetd starts `ferrix-greeter` (Qt 6/QML) inside cage on VT 7 as the unprivileged `_greetd` user; a successful login starts `ferrix-session`, which runs Wayfire with `/etc/ferrix/wayfire.ini`. Wayfire's autostart runs `ferrix-shell`, swayidle, and imports the display into the user's service manager so apps can start as transient services (`systemd-run --user`, slice `app.slice`), which keeps them alive if the shell restarts and groups them for the service manager.
- **Layer shell.** The shell's windows (wallpaper, bar, dock, launcher, panels) use wlr-layer-shell through LayerShellQt. Qt only shows child windows once their parent window is visible, so the wallpaper window is the QML root and the others are declared inside it. Each window's size is settled before it shows (the bar is created at the screen's width); a window that grows after its first frame would otherwise keep stale pixels.
- **Talking to the compositor.** The shell uses Wayfire's IPC socket (`$WAYFIRE_SOCKET`, 32-bit length + JSON) for the window list, focus, minimize, maximize, snap (`grid/slot_*`), the overview (`expo/toggle`), all-windows (`scale/toggle`), desktops (`vswitch/set-workspace`), decoration colours, blur and animation speed (`wayfire/set-config-options`, plural, with `{"section/option": value}`: Wayfire 0.9 has no singular method, and one unknown option fails the whole call, so colours, blur and motion go in separate calls). Wayfire reports layer surfaces with their scope as `app_id` (`ferrix-bar`, `ferrix-dock`…), which the blur rule matches. No key injection anywhere.
- **Shell over D-Bus.** `org.ferrix.Shell` on the session bus: `ToggleLauncher`, `ToggleOverview`, `ToggleWindows`, `ClosePanels`, `Lock`, `Dump`, `Repaint`, `SetTheme`, `SetDockPosition`. `ferrix-shell --toggle-launcher` etc. call it; Wayfire's `command` plugin binds Super to that.
- **Effects levels.** Auto picks Full with a real GPU driver and Basic otherwise (DRM driver name: virtio_gpu, bochs, simpledrm… count as none). Full asks Wayfire to blur behind the shell's panels; Basic uses solid panel colours. Without a GPU the shell and greeter also use Qt's software renderer. `ferrix-gpu-accelerated` is the one place that decides.
- **Drawing without a GPU (the root cause of half-drawn panels).** Mesa's software GL driver, llvmpipe, rasterises on worker threads, and under Wayfire and cage on a virtual GPU a frame could reach the screen before those threads finished: panels and windows showed in bands of unpainted 64-pixel tiles. The evidence: Qt's own render of each panel was complete, a full-screen redraw sometimes looked right, and the broken band always ended on a tile boundary. The session scripts set `LP_NUM_THREADS=0` when `ferrix-gpu-accelerated` reports no GPU, so llvmpipe finishes each frame on the calling thread; real GPUs are untouched. Tried and rejected on the way: Wayfire `--damage-rerender` and `WLR_SCENE_DEBUG_DAMAGE=rerender` (more drawing per frame, so worse), Qt's GL renderer on llvmpipe (garbage), hiding panels with `visible` (invisible items are not laid out, so a closed panel misjudged its size).
- **Defences kept in the shell.** Wayfire 0.9 answers a new layer surface with a 0×0 configure before the real size, so every shell window is mapped once at its final size and stays mapped: closed panels and the launcher are fully transparent, take no keyboard and a 1-pixel input region, and their surfaces only grow, and only while closed. Panel content keeps a constant layout while open (the accent row keeps its place in themes that have no accent). With the software renderer every frame is painted whole (`src/common/fullframes.h`): Qt Wayland 6.8 sometimes draws a frame into a fresh, empty buffer and copies nothing into it, so partial repaints could leave transparent holes. Qt's frame-callback limit is raised from 100 ms to 3 seconds (`QT_WAYLAND_FRAME_CALLBACK_TIMEOUT`) so a slow frame does not make Qt stop drawing a window.
- **Locking.** Super+L, the Lock button, 10 minutes idle and sleep all go through `loginctl lock-session` to swayidle, which runs swaylock (`ext-session-lock`, so input is cut off by the compositor, and a crashed locker leaves the screen locked). Wayfire 0.9 puts the lock surface on screen but does not redraw the output until something else changes, so the desktop stayed visible for seconds after locking although it no longer took input. The lock command therefore runs `ferrix-shell --repaint` once swaylock reports the lock in place, which makes every shell window repaint and the whole output redraw.
- **Logs.** Wayfire sends what it autostarts to /dev/null, so the shell and swayidle are started through `systemd-cat` and log to the journal (`journalctl -b -t ferrix-shell`); Wayfire itself logs to `$XDG_RUNTIME_DIR/ferrix-session.log`. A clean start of the shell logs nothing.
- **Security choices made here.** No X11 (`xwayland = false`), so apps can't read each other's windows or input. The greeter runs unprivileged and never lists root. Power actions go through logind and polkit from the user's session; nothing in the shell runs as root. The dock and launcher only start apps from desktop entries; the launcher never runs typed text as a command.
- **Honesty in the UI.** The security panel shows only what is true on the machine (firewall, app firewall, USB control: not yet; X11: off). The login screen says "not verified, test account enabled" on development builds. Volume and brightness controls appear only when the hardware has them.
- **Window frames.** `src/decoration` is Ferrix's own Wayfire plugin, `ferrix-decoration`, a fork of Wayfire 0.9's decoration plugin (MIT). It draws each theme's title bar from the design: buttons on the left (close, minimize, maximize), the title centred, Platinum pinstripes for Gray Classic, black stripes for Mono, the blue-gray bar and bevelled square buttons of Unix Classic, Gel's glossy blue buttons, and the hard drop shadow of the classic themes. Floating windows get a 6 px invisible margin that takes resize drags; tiled and maximized windows sit flush. The shell sets `ferrix-decoration/theme` over IPC (`ferrix-shell --set-theme NAME` does it from a terminal) and the plugin rebuilds every frame, keeping window contents the same size. Wayfire prefers server-side frames, so every app that allows it (GTK 3, foot, most Qt apps) gets the Ferrix frame; GTK 4 and libadwaita apps (GNOME Web) always draw their own GNOME title bars.
- **Fonts.** The classic themes use the design's typefaces, bundled because Debian does not package them: IBM Plex Sans (Unix Classic), Chivo (Gray Classic) and Pixelify Sans (Mono), all under the SIL Open Font License (`/usr/share/fonts/truetype/ferrix`, licences in `/usr/share/doc/ferrix-fonts`).
- **Apps.** The person behind Ferrix does not want GTK or KDE apps or looks, so Ferrix writes its own core apps in the shell's stack (Qt Quick/QML, drawn entirely by Ferrix; Qt is only the drawing engine, nothing of KDE). They share the theme tokens (`src/ui/Theme.qml`, `appTokens()` holds the design's sidebar, toolbar, content, selection, file-icon and window-button values) and `src/common/ferrixapp.*` (the desktop's look from `~/.config/ferrix/shell.json`, followed live; window move, maximize and minimize). Electron was considered and rejected for the desktop: no layer-shell on Wayland, several times the memory, and Chromium security updates Ferrix would have to ship itself.
- **Files (`src/files`).** The design's Files window: window buttons at the top of the sidebar, Places and Other (Trash, Computer), the disk's real encryption state at the bottom (read from the device-mapper chain under `/`), a toolbar with back, forward, the folder's name, pinstripes in the classic themes and search, the design's folder, document, image and package icons, and a status bar with item count and free space. Ferrix apps draw their own title area (frameless Qt windows); the frame plugin recognises `org.ferrix.*` app ids and adds only the theme's outline, hard shadow and resize margin around them. Double-click or Enter opens; Delete moves to the Trash; F2 renames in place; Ctrl+C, X and V copy and move (on the clipboard as file URLs, so other apps understand them); Ctrl+Shift+N makes a folder; Ctrl+H shows hidden files; Ctrl+F searches. The Trash follows the freedesktop.org spec, shows where each item came from, puts items back and asks before deleting for good. For safety Files never runs programs (executables, scripts, .desktop files, AppImages): it says to use Terminal instead. Package files (.deb, .rpm) get a message until the Software app exists. Not yet: drag and drop, list view, thumbnails, a progress bar for long copies, and network places.
- **Notes (`src/notes`).** The text editor, replacing GNOME Text Editor. The person behind Ferrix asked for the feel of a classic Notepad, so it is one plain text file per window with a menu bar (File, Edit, View) under the design's Notes title bar (window buttons, pinstripes in the classic themes, the file's name, "Edited" while there are unsaved changes), the page in the theme's content colours and a status bar (line and column, zoom, line endings, encoding). File: New, New Window, Open, Save, Save As, Show in Files, Close. Edit: undo and redo, clipboard, Find (as you type, match count, match case), Replace and Replace All (one undo step), Go to Line, Select All, Time and Date (F5). View: zoom (Ctrl+wheel too), word wrap, a monospaced font, the status bar; these are shared by all windows (`~/.config/ferrix/notes.conf`). Open and Save As are Ferrix's own dialogs (places, the folder's contents with non-text files dimmed, a name field that suggests the first line as the name, and a check before replacing a file). Menus work from the keyboard (F10 or Alt+F/E/V, arrows, Enter). Reading is careful: UTF-8, UTF-8 with BOM, UTF-16 with BOM and Latin-1 are recognised and written back the same way, Windows line endings are kept, files with zero bytes are refused as not text, devices and pipes are never opened, and files over 10 MB are refused. Saving is atomic (`QSaveFile`), keeps the file's permissions, writes through symbolic links, refuses read-only files (Save As instead), and asks before saving over a version another program wrote after the file was opened. Changes made by another program reload by themselves when there are no unsaved edits, and otherwise show a bar with Reload and Keep Mine. Unsaved text is copied every couple of seconds to `~/.local/state/ferrix/notes` (owner-only), so after a crash or power cut the next start of Notes reopens it. Files and the desktop open text files in Notes (`mimeapps.list`); the dock's GNOME Text Editor pin becomes Notes. Not yet: printing, spell checking, tabs within one window.
- **Desktop icons.** The design had no desktop icons; the person behind Ferrix asked for them on the right. Home and the Trash sit at the top right, then what's in `~/Desktop` (folders first), in columns running down and then leftwards, clear of the top bar and of the dock. Names sit on a dark label in the modern themes and on the theme's menu colour in the classic ones. Click selects (Ctrl adds), double-click or Enter opens (folders and the Trash in Files, files in their app; programs are never run, as in Files), Delete moves to the Trash, F2 renames in place. Right-click on an icon: Open, Show in Files, Rename, Move to Trash. Right-click on the desktop: New Folder, Appearance, Show Overview. `xdg-user-dirs-update` runs at login so Desktop, Documents and the rest exist.
- **Dock position.** Bottom (the design's place, the default), left or right, from quick settings ("Dock") or `ferrix-shell --set-dock left|right|bottom`; saved in `shell.json`. On a side the dock is a column centred below the top bar, tiles grow away from the edge, the running dot and the slide-away move to that edge, and names show beside the tiles. It still hides when a window covers it and comes back when the pointer touches that edge.
- **Opening files.** Files and the desktop open documents through `src/common/opener.*`, not `xdg-open`: the type comes from Qt's MIME database, the app from the freedesktop.org `mimeapps.list` files (the user's `~/.config/mimeapps.list` first, then Ferrix's `/usr/share/applications/mimeapps.list`) and then from installed apps' `MimeType=` lines, Ferrix's own first. The file is passed as its own argument (never through a shell) and the app starts as a transient user service. `xdg-open` was dropped because, without the `file` tool, it could not tell a text file's type and handed it to the web browser. Programs and package files are still refused.
- **The other stand-ins.** GNOME Web is still the browser (GTK 4/libadwaita, with GNOME's title bar). foot is the terminal. They are next to be replaced or framed.
- **Known gaps for later.** The lock screen is swaylock on the dimmed Frosted wallpaper (`/usr/share/ferrix/lock.png`, `/etc/swaylock/config`), not the designed one with the clock and avatar. Hot corners, drag-to-dock install, the AI panel and notifications are not built. Wi-Fi joining waits for the security milestone (iwd is installed). The compositor's `command` plugin logs harmless "compound option" errors on start.
- **Testing without a screen.** `scripts/run.sh --gui` drives QEMU with a virtual GPU; the development harness takes screenshots over the QEMU monitor and sends pointer and key events over QMP (`input-send-event` with the display device, not the input device, as `device`).
