# Ferrix

Ferrix is a Debian-based Linux distribution for people who care about privacy and security but don't want to become Linux experts. It runs on arm64 and x86_64.

**Status:** early development. arm64 and x86_64 images boot in QEMU to the Ferrix login screen and desktop (milestones M1, M3 and M4). USB images for real PCs are built but not yet tried on hardware. The full design is in [docs/design.md](docs/design.md).

## Build on a Mac

Images are built inside a small Debian 13 virtual machine managed by [Lima](https://lima-vm.io), and booted on the Mac with QEMU.

Every command below also has a short `make` name, and `make` on its own lists them all with what each does (the `Makefile` at the top; each runs a script in `scripts/` and prints it). The everyday ones:

```bash
make compile APP=notes
```

```bash
make image
```

```bash
make run
```

`make compile` checks a change in a minute or two without making an image; `make push APP=notes` then puts that app into the machine `make run` started, in seconds (development arm64 images: it swaps in only the files that changed, keeps each one's owner, mode and capabilities, and an app that's open keeps its old copy until reopened; `scripts/push.py`); `make image` builds one only when something changed since the last; `make status` says which images in `out/` are out of date and what is running; `make doctor` checks that the Mac and the build VM are ready.

### One-time setup

```bash
brew install lima
```

```bash
scripts/vm.sh create
```

This creates the `ferrix-build` VM: Debian 13, arm64, using Apple's virtualization framework. It also installs mkosi, plus the emulators needed to build x86_64 images.

### Build and boot

```bash
scripts/build.sh arm64
```

```bash
scripts/run.sh arm64
```

- arm64 images boot natively and quickly on Apple Silicon.
- x86_64 images build through emulation and boot in an emulated PC, which is slower but works:

```bash
scripts/build.sh x86-64
```

```bash
scripts/run.sh x86-64
```

Add `--gui` to `scripts/run.sh` for a window that boots like a real PC, with the Ferrix splash, or `--usb` to attach the image as a USB stick. Press Ctrl-A then X to quit the text console. The VM runs on its own copy of the image (`out/<target>/vm-disk.img`, an instant APFS clone made again after each build), sized as a 16 GB disk; Ferrix grows into it on first boot, as it does on a USB stick.

Development images have a test account for the login screen: user `dev`, password `ferrix`. The serial console logs in as root automatically. Both are for testing only and must never be shipped (the release profile, still to come, turns them off with `FERRIX_DEV=0`).

### The desktop

`scripts/run.sh arm64 --gui` opens a window that boots to the login screen. Log in as `dev`. Screenshots from the arm64 image are in [docs/images/desktop](docs/images/desktop): the login screen, desktop with its icons, the dock at the bottom, left and right, launcher, quick settings, calendar, security panel, app menu, overview, two of the themes and the lock screen. What's there:

| Part | What it is |
|---|---|
| Startup | The Plymouth splash in steel and gold: brushed dark steel, the steel-and-gold vault door, "FERRIX" in silver and a gold spinner. On an encrypted disk it asks for the PIN on the same screen. |
| Login screen | `ferrix-greeter`, run by greetd inside cage, in steel and gold whatever the theme: clock and date, the person's picture with a gold ring, the password field and Sign in, battery, network, keyboard layout, and accessibility and power menus. Picks the person, takes the password, starts the session. |
| Compositor | Wayfire, configured in `/etc/ferrix/wayfire.ini` (Wayland only, no X11). |
| Shell | `ferrix-shell`: wallpaper with the desktop icons (Home, Trash and the Desktop folder, down the right side), top bar (status in three styles or a custom mix, live activity meters, a camera and microphone indicator, fits itself to narrow screens; screenshots in [docs/images/topbar](docs/images/topbar)), dock (bottom, left or right, from quick settings), launcher and the top bar's panels, as layer-shell windows. Every theme comes with six pictures: three photographs and three 3D renders from Ferrix's own renderer, with dithered and posterised versions for the classic themes (`branding/wallpapers`, turned into WebP when the image is built). The classic themes start on their patterns. |
| Uninstalling | Drag an app from the dock or the launcher onto the dock's Trash, or right-click it › Uninstall…, or use Control Panel › Software. One dialog asks, with the administrator's password in the same card, and the app goes right away, with the libraries only it needed; its settings can go to the Trash too. Apps that came with Ferrix can't be removed (the root helper `ferrix-software-helper` refuses everything the image was built with). |
| Administrator prompt | The shell is the session's polkit agent: when a program asks to act as an administrator (`pkexec`, the Software helper), the password prompt is the desktop's own, in every theme. |
| Files | `ferrix-files`, Ferrix's file manager, in the same look as the desktop and all six themes (screenshots in [docs/images/files](docs/images/files)). The sidebar, the folder and a details pane float as three panels; picture and PDF previews (kept in the standard thumbnail cache), USB sticks in the sidebar with how full they are and Eject (ext4 sticks open with a click; Format erases a stick as exFAT, FAT or ext4, chosen by what it should work with), path pills (start typing in a folder to type a path instead, with suggestions and Tab to complete; Copy Path beside them and Ctrl+Shift+C), icons or a sortable list, search that also looks in subfolders, drag to move or copy, with a progress card (speed, time left, pause, stop) and Undo (Ctrl+Z). Quick Look (Space), zip/tar/7z/rar/ISO and single compressed files unpacked with a double-click (zips made too), tabs and side by side (F3), pinned folders and Recent, Open With and Open in Terminal, renaming many at once, colour tags, password-protected sticks (Format, unlock when plugged in), and Network: Windows/Samba (SMB 3) and SFTP shares, found on the network or by address. Trash with put back. It never runs programs. |
| Notes | `ferrix-notes`, the text editor, in the spirit of a classic Notepad: one file per window, File/Edit/View menus, find and replace, go to line, word wrap, zoom and a status bar, with Ferrix's own Open and Save dialogs (screenshots in [docs/images/notes](docs/images/notes)). It opens text files from Files and the desktop, keeps a recovery copy of unsaved text, and asks before saving over a file another program changed. |
| Terminal | `ferrix-terminal`, Ferrix's own terminal (Super+T): the Ferrix title bar, tabs, and a page whose colours, type and cursor follow the theme live (JetBrains Mono, IBM 3270, Terminus, DejaVu Sans Mono). Terminal emulation by libvterm. Copy and paste with Ctrl+Shift+C/V, new tab Ctrl+Shift+T, 10,000 lines of history. Screenshots in [docs/images/terminal](docs/images/terminal). |
| Shell | zsh for every account, with Ferrix's defaults (`/usr/share/ferrix/zsh/ferrix.zsh`): a two-line prompt with the folder and git branch, shared history, completion menus, and suggestions and highlighting as you type. |
| Browser | Firefox ESR in the Ferrix look: the Ferrix title bar on top, then tabs, toolbar, address bar and menus restyled per theme and following theme changes live (`/usr/lib/firefox-esr/ferrix.cfg`, `/usr/share/ferrix/firefox/ferrix.css`). Telemetry, studies, Pocket and sponsored content off; HTTPS-only and strict tracking protection on. |
| Control Panel | `ferrix-control-panel`, Ferrix's settings: a searchable home grid and pages with a sidebar. Each item has an illustrated icon drawn for each theme. Built pages read the real system: Appearance (theme, the top bar's style, meters and size, accent, effects), Wallpaper (Ferrix's pictures and photographs per theme, the theme's pattern, or your own pictures, which are copied into a collection, plus a slideshow that changes them hourly or daily), Fonts (choose and install, text size), Environment & Aliases (variables, the search path PATH as a list of folders checked as you edit, and aliases), Hardware (every device and its driver), Drivers, Security Center, Certificates (yours, other people's and the authorities you trust; make one or a request for your organization; import and export .p12, .pem and .crt), Software (installed apps with Uninstall…, default and startup apps), Displays (resolution, scale, night light) and About. Screenshots in [docs/images/controlpanel](docs/images/controlpanel). |
| Task Manager | `ferrix-task-manager`: apps, background tasks and Ferrix itself with their processor, memory and disk use, End task, 90-second graphs of CPU, memory, disk and network, and the system's services. Screenshots in [docs/images/taskmanager](docs/images/taskmanager). |
| Console | `ferrix-console`: this boot's log, live, by topic and level, with what each message means in plain words, and crash reports from systemd-coredump. Screenshot in [docs/images/console](docs/images/console). |
| Disk Usage | `ferrix-disk-usage`: how full the drive is, a map of your home folder to click through, and ways to free space. Screenshot in [docs/images/diskusage](docs/images/diskusage). |
| Installer | `ferrix-installer`: install an app by opening a software package or dragging it onto Applications (first in Files' sidebar) or the launcher button. Packages show as the app inside them, never as file names or formats. One plain question (who made it, what it can reach, for whom); system packages need an administrator's password and are checked by `ferrix-software-helper install`; single-file apps install just for you into `~/Applications`. Files › Applications lists installed apps; drag one to the Trash to uninstall. Screenshots in [docs/images/installer](docs/images/installer). |
| Security | Firewall (nftables: nothing from outside gets in), app firewall (OpenSnitch's engine, answered by Ferrix's own service `ferrix-securityd`: apps you install ask before going online, by site; a changed app asks again; Quiet mode; Block all network), USB control (USBGuard: keyboards and network adapters ask; nothing new while locked), AppArmor for Ferrix Reader, Ferrix Pictures, Ferrix Video, Ferrix Audio, Ferrix Recorder, Mail and the Installer, and a Standard or Strict level. The questions are Ferrix's own cards at the top right. Security Center shows and changes all of it; Network Monitor shows which app talks to which site, with a world map. Screenshots in [docs/images/security](docs/images/security). |
| Look | Ferrix's apps (all but Whiteboard and the Screenshot editor, which keep their own canvases) float their sidebar and page as separate panels on the window's backdrop, after Ferrix USB Maker: the blurred desktop in Frosted and Glass, Gel's blue gradient, stripes with bevelled panels in the classic themes, a checker in Mono. Glass is charcoal glass with light text. Every theme has a dark version (Frosted Night, Glass Midnight, Gel Slate, Unix Classic Night, Gray Classic Charcoal, Mono Inverted), from Appearance or Quick settings. Ferrix's own apps show their illustrated icon for the theme in the dock, launcher and Files. |
| Notifications | The shell is the notification server: banners at the top right, the list under the calendar, a count on the bell, Do Not Disturb. A day after installing a package, a notification offers to move it to the Trash. |
| Calculator | `ferrix-calculator`: a plain keypad for everyday sums (percentages, totals), opening into a worksheet with live answers, graphs, step-by-step solving, units and a programmer's view. The maths is libqalculate; currency rates update only when you ask. |
| Ferrix Reader | `ferrix-reader` (was Ferrix PDF): reads EPUB books in a library (covers, Reading now, two pages or scrolling, Look, contents, bookmarks, highlights in five colours with notes, search; books laid out by MuPDF in the sealed helper `ferrix-reader-book`, DRM books refused, notes kept beside each book); read, mark up, sign, fill, redact and reshape PDFs (Poppler shows pages, qpdf changes them; night colours), and read Markdown files with their pictures, then save them as PDF. Scans from the glass, the feeder (both sides) or a phone, with pages found, straightened and made searchable (Tesseract, on this computer); straightens any page; opens a folder of Markdown and PDF files as one document. Every PDF is read in a sealed helper (`ferrix-pdf-render`) that can reach nothing, also for Files' thumbnails and previews. No AI. |
| Paint | `ferrix-paint`: paint in layers (opacity, eight blend modes, hide, lock), with eight brushes and tablet pressure, shapes that tidy themselves when you hold still, text, fills, selections (rectangle, lasso, magic wand, same colour), brightness and contrast, hue and saturation, levels, and blur, sharpen, pixelate and grain. Saves OpenRaster (.ora), which other painting apps open, and PNG, JPEG and WebP. |
| Ferrix Pictures | `ferrix-pictures`: see pictures of every common kind, iPhone HEIC, camera raw, PSD, SVG and moving GIF/WebP/APNG included: zoom, the folder as tiles, compare, slideshow, Info with the camera's settings and where it was taken (removed in one click), lossless turning, print, set as wallpaper. Edit: light and colour, curves, crop and straighten, twelve looks, heal and red eye, mark up and hide, resize, and save as JPEG, PNG, WebP, AVIF, HEIC, JPEG XL and more, one or many at once. Reads pictures behind walls (no network); Files' previews of the rarer kinds come from it too. No AI. |
| Ferrix Video | `ferrix-video`: plays every common video and sound file through Debian's FFmpeg (mpv's library), with styled subtitles (and a second language), sound tracks and speed, chapters, the folder as a playlist, carry on where you left off, A–B loops, frame steps, saving a frame or a clip, turn and crop, HDR toned for the screen, picture-in-picture on top of everything, media keys, and the screen kept awake. Plays behind walls: a file can't make it go online. What can't play is said plainly: locked streaming services and shop-bought DVDs and Blu-rays. |
| Ferrix Audio | `ferrix-audio`: your music from Music as albums, songs, artists and playlists, with covers, search and sorting; no gaps between songs, even loudness (ReplayGain), a ten-band equalizer, speed, a sleep timer, lyrics in time from `.lrc` files, tags and covers for one song or many, a mini player on top, and playing on Bluetooth or a TV or speaker by Cast. Plays MP3, AAC/M4A, FLAC, ALAC, WAV, AIFF, Ogg, Opus, WMA, APE, WavPack and DSD. No network at all; tags are read by a sealed reader. The top bar shows what plays, from any app. |
| Ferrix Recorder | `ferrix-recorder`: records from any microphone, the sound the computer plays (it asks first) or both; pause lets go of the microphone; live waveform and meter, named markers; small files (Voice: Opus with silence almost free, about 7 MB an hour), Music, Lossless, M4A and WAV; trim, cut and split without re-encoding, offline noise reduction (no AI), tags and search; share by Nearby Share. Recordings stay on this computer. |
| Mail | `ferrix-mail`: Gmail, Outlook and any IMAP/SMTP account, with S/MIME signing and encryption from Control Panel › Certificates, and plain-words banners for signed, encrypted and Microsoft-protected mail. |
| Passwords | `ferrix-passwords`: like macOS Passwords. Logins, two-step codes, secure notes, security warnings (weak and reused, checked on the computer only), recently deleted for 30 days, and a locked export file for moving to a new install. Nothing leaves the computer otherwise. Firefox fills from it through the Ferrix Passwords add-on; Firefox's own password manager is off. Passkeys too: the keyring makes and keeps the key, sites in Firefox get only signatures, and they move to a new install inside the locked export. |
| Ferrix Store | `ferrix-store`: apps from Flathub, walled (Flatpak). Checked publishers only unless you turn on community apps; an app's page draws what it can reach; risky ones warn first; checked apps install with no password, removing asks the administrator. Updates in the background, and an app can go back to its previous version. Ferrix's own portals give store apps its file picker, printing, email and theme. |
| Packages in boxes | A .deb or AppImage from a website: if Ferrix Store has the same app, Ferrix offers that walled copy first; otherwise it goes into your own Debian apps box (Lockers), sees only your visible folders, and shows in Apps with a badge. An .rpm goes into a Fedora box. Packages that need the system itself are refused, with another way offered. Control Panel › Software lists everything installed, whatever its home. |
| Add-ons and drivers | Signed system add-ons (systemd-sysext images, signed with Ferrix's Secure Boot key): NVIDIA's driver picked by card (open modules for Turing and newer), and QEMU for virtual machines, fetched the first time you make one. An update waits for the add-ons it needs; a security fix can go ahead with simple graphics. |
| Downloads | `ferrix-downloads`: big files in parallel pieces that carry on after a restart, checksums checked (a file that doesn't match is locked), a speed limit and set hours, metered networks respected. Firefox hands it files over 20 MB; downloads by box and store apps are listed and checked too, without opening their walls. |
| Lockers | `ferrix-lockers`: containers (rootless Podman), Linux boxes with their own home, and virtual machines (QEMU in Ferrix's own window: Windows 11 with a virtual security chip and Secure Boot, any Linux disc, shared folders, USB devices, snapshots). The firewall names each one. |
| Printing | One print sheet for every app with a live preview, for printers that need no driver (IPP Everywhere, AirPrint-compatible, IPP over USB), Save as PDF, and a printing card in the corner. Store apps print and send email through Ferrix's portals; email opens in Ferrix Mail and is never sent before you press Send. |
| Built-in AI | Off until you turn it on. A local model (llama.cpp) behind walls: no network at all, sees only what you hand it, suggests and you click; picked by this computer's memory and downloaded only with your say. Ask Ferrix from the launcher, Explain this request on security questions, and an AI log in Security Center. |
| Keyring | `ferrix-keyring`, Ferrix's login keyring: unlocked by the login password (PAM), encrypted at rest (Argon2id, AES-256-GCM), speaks the Secret Service for Mail and other apps, and asks for passwords in its own prompt. Website passwords lock again 5 minutes after you last typed your password. |
| Power menu | The power button at the right end of the top bar (or the top-right corner): who is signed in, Lock, Sleep, and Log out, Restart and Shut down, which ask once with a minute's countdown and let open apps save their work first (screenshots in [docs/images/power](docs/images/power)). |
| Network, Bluetooth and Sound | Control Panel › Network (Wi-Fi with a private address per network, join, details, trust this network, wired), Bluetooth (pair with a code, battery, visible only while the page is open) and Sound (outputs, inputs with a level meter, volume per app); passwords and pairing codes are asked in one card from the shell; Quick settings has Wi-Fi, Bluetooth, Do Not Disturb and Night light tiles, the nearby networks and where sound plays. Screenshots in [docs/images/connectivity](docs/images/connectivity). |
| Users, Power, Keyboard | Control Panel › Users (add and remove people, administrators, your picture and password, log in by itself), Power & Battery (battery health, 80% charge limit, power modes, screen off and sleep, lid and power button) and Keyboard & Mouse (layouts, key repeat, mouse, touchpad, and every desktop shortcut, changeable). Screenshots in [docs/images/everyday](docs/images/everyday). |
| The last eight Control Panel pages | Desktop & Dock (a live picture of your desktop with the hot corners set beside it, dock size, magnify, hiding, desktop items and drives), Notifications (Do Not Disturb on a schedule, while sharing or full screen; each app’s week and banners / list only / off), Language & Region (languages, formats shown as samples, time zone on a world map with the night side), Accessibility (text and pointer size with a preview, zoom, high contrast, inverted colours, less motion, less glass), Printers & Scanners (driverless printers and scanners, toner, queue, scanning to PDF), Updates & Recovery (version, recovery mode), Backup (encrypted with restic, hourly, restore a file from a timeline) and Privacy (camera and microphone off for every app, today’s timeline of who used them, recent files). Screenshots in [docs/images/everyday](docs/images/everyday) and [docs/images/system](docs/images/system). |
| Remote access | Control Panel › Sharing & Casting: remote login (SSH) and remote desktop (VNC), off until turned on with the administrator's password; keys only, only on the network you're on, off again by itself after 4 hours by default; each remote desktop connection asks on the screen first. The top bar shows Remote and Screen shared while they're in use; Strict keeps them off. Screenshots in [docs/images/remote](docs/images/remote). |
| Lock screen | swaylock on the dimmed Ferrix wallpaper: after 5 minutes idle (2 at Strict), before sleep, with Super+L or Lock in the power menu. |

Keys: **Super** opens the launcher; **Super+Tab** the overview of desktops; **Super+Space** all windows; **Super+T** a terminal; **Super+F** files; **Super+L** locks; **Super+M** maximizes; **Super+H** minimizes; **Super+Q** closes; **Super+←/→/↑/↓** snap; **Super+Ctrl+←/→** switch desktops; **Alt+Tab** switches windows.

The look follows six themes (Frosted, Glass, Gel, Unix Classic, Gray Classic, Mono) and an effects level (Auto, Full, Balanced, Basic) from the quick settings panel. Auto follows the graphics driver: machines without a real GPU get the Basic look. Settings are saved in `~/.config/ferrix/shell.json`.

The shell, the greeter and the apps live in `src/` and are compiled into the image by `mkosi.build.chroot`. To iterate without a full image build, compile them in the build VM (all of them, or the folders of `src/` named in `APP=`; `make apps` lists them):

```bash
make compile APP="shell notes"
```

It builds in the VM's `/var/tmp/ferrix-dev` with the image's settings but no debugging information, two jobs at a time (`JOBS=`), and never alongside an image build: while one runs it says so and stops, as the VM's memory isn't enough for both (`scripts/dev.sh`). `make tests` builds and runs the test programs offscreen (`APP=clocks` for one), and `make check` runs those, the compile and the QML check (`qmllint`, `scripts/lint.sh`) together.

Inside a running image, the shell's messages are in the user's journal, and Wayfire's in the login's runtime folder:

```bash
journalctl -b -t ferrix-shell
```

### Boot a real PC from a USB stick

VM images leave out device firmware to stay small. The `hardware` profile adds it (graphics, Wi-Fi, audio, CPU microcode) and makes the screen the main console:

```bash
scripts/build.sh x86-64 hardware
```

Then write it to a USB stick. Run the script without a disk first to list external disks:

```bash
scripts/usb.sh
```

```bash
scripts/usb.sh disk4
```

The image carries little empty room: on first boot Ferrix grows its system partition to fill the stick. The script erases the whole stick. It only accepts an external whole disk, refuses disks over 300 GB, shows what is on the disk, and asks you to type its name before writing. On the PC, turn Secure Boot off (Ferrix isn't signed yet) and pick the USB stick from the boot menu. Ferrix's own boot menu then shows for 4 seconds with two entries: the normal one, and **Ferrix (safe graphics)**, which draws the desktop in software on the firmware's screen. Use that one if the login screen doesn't appear (some NVIDIA cards with the open nouveau driver, very new GPUs): it is slower, but works on any card.

To check the image in QEMU first, boot it as a USB stick, the way the PC will see it (`--gui` for a window with the login screen; without it you get a text console):

```bash
scripts/run.sh x86-64-hardware --usb --gui
```

#### If this PC uses Secure Boot

The install stick (the `sealed` profile, `scripts/build.sh x86-64 sealed`, written with Ferrix USB Maker or `scripts/usb.sh`) is signed with Ferrix's key and carries that key on its start-up partition as `ferrix-mok.der`. A PC with Secure Boot on starts only what it trusts, so the first time the stick starts on such a PC, a blue key screen (shim's MokManager, the PC's own screen, not Ferrix's) asks once to trust the key. Use the arrow keys and Enter; the mouse doesn't work there:

1. **Press a key within 10 seconds** at "Press any key to perform MOK management".
2. Choose **Enroll key from disk**.
3. Choose the stick, then **ferrix-mok.der**.
4. Choose **Continue**.
5. Choose **Yes** (the menu lists No above Yes).
6. Choose **Reboot**. The stick then starts Ferrix; each PC asks only once.

Missed the 10 seconds? Restart with the stick in: the blue screen comes back. Ferrix USB Maker shows these steps with pictures after it writes a stick ("Show me how" on its last screen).

The other way: turn Secure Boot off in the PC's firmware settings (often a key like F2, F10, F12 or Del as it starts). Ferrix starts without the key, and once Ferrix is installed you can turn Secure Boot on again: the installer gets the PC ready for it.

### Making a release

Builds signed with Ferrix's real keys, which live only in an encrypted disk image on this Mac and its copy on a USB stick. Making and backing up the keys, once, step by step: [keys/README.md](keys/README.md). Then each release:

```bash
scripts/release-keys.sh mount        # asks for the passphrase; read-only
FERRIX_UPDATE_URL='https://github.com/shafqatu/ferrix-updates/releases/download/{arch}-{channel}' \
FERRIX_PROJECT_URL=https://github.com/shafqatu/Ferrix \
FERRIX_BUILD_BY=release scripts/build.sh x86-64 sealed,hardware 1.0.0 --release
scripts/publish.sh add x86-64-sealed-hardware 1.0.0 stable
scripts/release-keys.sh unmount
scripts/publish.sh how github     # the gh commands that upload it; prints only
```

The release build has no development account or wording, keeps the keys in the build VM's memory only while it runs, checks its own result, and refuses the development keys or an address that isn't https. `out/publish/` is the signed folder for any static web host: `scripts/publish.sh how` says how to upload it (nothing uploads it for you), and `FERRIX_UPDATE_URL` is where it will be. `--release-test` and `scripts/publish.sh --test` do the same with a TEST RELEASE key image (`scripts/release-keys.sh --test create`) and a local address, for trying it in QEMU. Details: docs/design.md, "Release builds, keys and publishing".

### Branding

The logo and splash images start as SVGs in `branding/`. After changing one, render the PNGs the image uses, then commit them:

```bash
scripts/branding.sh
```

## Layout

| Path | What it is |
|---|---|
| `docs/design.md` | Every design decision, and the build roadmap |
| `mkosi/` | The image definition: packages, architecture-specific settings, and files copied into the image |
| `mkosi/mkosi.profiles/` | Optional additions, such as `hardware` for real PCs |
| `mkosi/mkosi.images/initrd/` | Ferrix's initrd: mkosi's standard recipe plus the boot splash |
| `mkosi/mkosi.branding/` | Files for both the image and the initrd: os-release, the Plymouth theme |
| `branding/` | Logo and splash sources (SVG), exported from the design canvas |
| `packages/` | Ferrix's own Debian packages, built by `scripts/build.sh` |
| `src/` | The shell (`src/shell`), the login screen (`src/greeter`), Files (`src/files`), Notes (`src/notes`), Terminal (`src/terminal`), Control Panel (`src/controlpanel`), Task Manager (`src/taskmanager`), Console (`src/console`), Disk Usage (`src/diskusage`), their shared QML (`src/ui`) and C++ (`src/common`), the root helper for uninstalling apps (`src/admin`), the keyring (`src/keyring`), Calculator, Ferrix Reader, Mail, Passwords and its Firefox add-on (`src/calculator`, `src/reader`, `src/mail`, `src/passwords`, `src/passwords-firefox`), and the Wayfire plugin that draws window frames (`src/decoration`) |
| `build/lima-ferrix.yaml` | The build VM definition |
| `scripts/` | `vm.sh` manages the build VM, `build.sh` builds an image, `run.sh` boots it in QEMU, `usb.sh` writes it to a USB stick, `branding.sh` renders the branding PNGs, `lint.sh` checks the QML |
| `out/` | Built images (not committed) |
