# Ferrix

Ferrix is a Debian-based Linux distribution for people who care about privacy and security but don't want to become Linux experts. It runs on arm64 and x86_64.

**Status:** early development. arm64 and x86_64 images boot in QEMU to the Ferrix login screen and desktop (milestones M1, M3 and M4). USB images for real PCs are built but not yet tried on hardware. The full design is in [docs/design.md](docs/design.md).

## Build on a Mac

Images are built inside a small Debian 13 virtual machine managed by [Lima](https://lima-vm.io), and booted on the Mac with QEMU.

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

Add `--gui` to `scripts/run.sh` for a window that boots like a real PC, with the Ferrix splash, or `--usb` to attach the image as a USB stick. Press Ctrl-A then X to quit the text console.

Development images have a test account for the login screen: user `dev`, password `ferrix`. The serial console logs in as root automatically. Both are for testing only and must never be shipped (the release profile, still to come, turns them off with `FERRIX_DEV=0`).

### The desktop

`scripts/run.sh arm64 --gui` opens a window that boots to the login screen. Log in as `dev`. Screenshots from the arm64 image are in [docs/images/desktop](docs/images/desktop): the login screen, desktop with its icons, the dock at the bottom, left and right, launcher, quick settings, calendar, security panel, app menu, overview, two of the themes and the lock screen. What's there:

| Part | What it is |
|---|---|
| Login screen | `ferrix-greeter`, run by greetd inside cage. Picks the person, takes the password, starts the session. |
| Compositor | Wayfire, configured in `/etc/ferrix/wayfire.ini` (Wayland only, no X11). |
| Shell | `ferrix-shell`: wallpaper with the desktop icons (Home, Trash and the Desktop folder, down the right side), top bar, dock (bottom, left or right, from quick settings), launcher and the top bar's panels, as layer-shell windows. |
| Files | `ferrix-files`, Ferrix's file manager, in the same look as the desktop and all six themes (screenshots in [docs/images/files](docs/images/files)). Folders, search, new folder, rename, copy and move, Trash with put back. It never runs programs. |
| Notes | `ferrix-notes`, the text editor, in the spirit of a classic Notepad: one file per window, File/Edit/View menus, find and replace, go to line, word wrap, zoom and a status bar, with Ferrix's own Open and Save dialogs (screenshots in [docs/images/notes](docs/images/notes)). It opens text files from Files and the desktop, keeps a recovery copy of unsaved text, and asks before saving over a file another program changed. |
| Lock screen | swaylock on the dimmed Ferrix wallpaper: after 10 minutes idle, before sleep, with Super+L or the Lock button. |

Keys: **Super** opens the launcher; **Super+Tab** the overview of desktops; **Super+Space** all windows; **Super+T** a terminal; **Super+F** files; **Super+L** locks; **Super+M** maximizes; **Super+H** minimizes; **Super+Q** closes; **Super+←/→/↑/↓** snap; **Super+Ctrl+←/→** switch desktops; **Alt+Tab** switches windows.

The look follows six themes (Frosted, Glass, Gel, Unix Classic, Gray Classic, Mono) and an effects level (Auto, Full, Balanced, Basic) from the quick settings panel. Auto follows the graphics driver: machines without a real GPU get the Basic look. Settings are saved in `~/.config/ferrix/shell.json`.

The shell and greeter live in `src/` and are compiled into the image by `mkosi.build.chroot`. To iterate without a full image build, compile them in the build VM:

```bash
scripts/vm.sh shell
```

then inside the VM `cmake -G Ninja -S src -B /tmp/build && ninja -C /tmp/build` (the build tools are listed under `BuildPackages=` in `mkosi/mkosi.conf`).

To check the QML with `qmllint` before a build (it needs one arm64 build first, for the module paths):

```bash
scripts/lint.sh
```

Inside a running image, the shell's messages are in the user's journal, and Wayfire's in the login's runtime folder:

```bash
journalctl -b -t ferrix-shell
```

### Boot a real PC from a USB stick

VM images leave out device firmware to stay small. The `hardware` profile adds it (graphics, Wi-Fi, audio, CPU microcode) plus Wi-Fi tools, and makes the screen the main console:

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

The script erases the whole stick. It only accepts an external whole disk, refuses disks over 300 GB, shows what is on the disk, and asks you to type its name before writing. On the PC, turn Secure Boot off (Ferrix isn't signed yet) and pick the USB stick from the boot menu.

To check the image in QEMU first, boot it as a USB stick, the way the PC will see it:

```bash
scripts/run.sh x86-64-hardware --usb
```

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
| `src/` | The shell (`src/shell`), the login screen (`src/greeter`), Files (`src/files`), Notes (`src/notes`), their shared QML (`src/ui`) and C++ (`src/common`), and the Wayfire plugin that draws window frames (`src/decoration`) |
| `build/lima-ferrix.yaml` | The build VM definition |
| `scripts/` | `vm.sh` manages the build VM, `build.sh` builds an image, `run.sh` boots it in QEMU, `usb.sh` writes it to a USB stick, `branding.sh` renders the branding PNGs, `lint.sh` checks the QML |
| `out/` | Built images (not committed) |
