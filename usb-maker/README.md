# Ferrix USB Maker

The app people download to put Ferrix on a USB stick, so they can start a PC from it. It runs on Windows, macOS and Linux, on 64-bit Intel/AMD and ARM computers:

| Computer | Download |
|---|---|
| Mac (Apple Silicon and Intel) | `Ferrix-USB-Maker-<version>-macos-universal.dmg` |
| Windows PC (x64) | `Ferrix-USB-Maker-<version>-windows-x64-setup.exe`, or the `.exe` on its own |
| Windows on ARM | `Ferrix-USB-Maker-<version>-windows-arm64-setup.exe`, or the `.exe` on its own |
| Linux, x86_64 | `Ferrix-USB-Maker-<version>-linux-x86_64.AppImage` (or `.deb`) |
| Linux, ARM64 | `Ferrix-USB-Maker-<version>-linux-aarch64.AppImage` (or `.deb`) |

There are no 32-bit builds: Ferrix itself needs a 64-bit PC.

The design is on the Ferrix design canvas: the boards "USB Maker, dressed as Ferrix" (every screen) and "USB Maker in all six looks", next to the first flow. The window is dressed as Ferrix itself, so people see what they're about to start: the look's own wallpaper behind glass panels (or bevels, in the classic looks), a side panel with the steps and Ferrix's six looks to try, and, while the stick is written, a slideshow of real Ferrix screenshots. On Ferrix it opens in the desktop's own look.

## What it does

1. **Image.** Choose a Ferrix image file (`.raw` or `.img`, also packed as `.zst` or `.xz`), or drop it on the window. It says what the image is (Ferrix for 64-bit PCs, or for ARM), how big it is and when it was built. It refuses an image whose partition table describes more than the file holds (a build that's cut short or still running) and, like `scripts/usb.sh`, warns when a newer Ferrix build sits next to it. Downloading a Ferrix release will appear here once there are releases (see [Releases](#releases-later)).
2. **USB stick.** Only USB sticks, SD cards and other removable disks are listed: never the computer's own disks, never the disk it started from. Sticks that are too small for the image are greyed out, and so are disks over 300 GB (usually backup drives) unless "Allow disks over 300 GB" is ticked. Each stick shows what's on it now.
3. **Write.** A confirmation names the stick and what's on it, and you type the stick's short name (`disk4`, `Disk 2`, `sdb`) to erase it. Only then does the computer ask for an administrator's password. The app writes the image, reads the whole stick back past any cache and compares SHA-256 fingerprints, then ejects it and shows how to start a PC from it, with pictures of the blue key screen a PC with Secure Boot on shows the first time ("Show me how").

If the stick is unplugged or swapped between confirming and writing, nothing is written. If the image changes while it's written, or what's read back differs, it says so and where.

### How each system is asked for permission

| | Asked when | How |
|---|---|---|
| macOS | Erase and write | `/usr/libexec/authopen` shows the system's own password window and hands the app that one disk. Nothing is installed and nothing keeps running as root. |
| Windows | Erase and write | The app starts a short-lived copy of itself as administrator (the UAC prompt). That copy locks and dismounts the stick's volumes, clears its partition table, writes `\\.\PhysicalDriveN`, checks it and exits; progress comes back over a named pipe. |
| Linux | Erase and write | udisks unmounts the stick and opens it after polkit asks (on Ferrix, in Ferrix's own password card). Run as root, it unmounts and opens the disk itself. |

## First time you open it

The builds aren't signed yet, so each system asks once:

- **macOS:** open the `.dmg` and drag Ferrix USB Maker to Applications. The first time, macOS says it can't check the app: open System Settings › Privacy & Security and choose **Open Anyway**.
- **Windows:** SmartScreen says "Windows protected your PC": choose **More info › Run anyway**. Windows 11 has the WebView2 runtime the window needs; the installer fetches it on older Windows 10.
- **Linux:** make the AppImage executable (`chmod +x Ferrix-USB-Maker-*.AppImage`) and run it. The `.deb` needs udisks2, which desktop systems have.

After writing on Windows, Windows may offer to format the stick, because it can't read Ferrix's partitions. Choose **Cancel**.

## Building

Everything is in this folder:

```
usb-maker/
  core/          the engine (Rust): disks, images, writing and checking, the Windows helper
  src-tauri/     the app (Tauri 2): commands, the command line, icons, bundle settings
  ui/            the window: plain HTML, CSS and JavaScript, fonts included
  scripts/       build and test scripts
```

The workflow `.github/workflows/usb-maker.yml` (at the repository root) builds all five downloads on GitHub's runners on each push that changes `usb-maker/`, and uploads them to the run. Pushing a tag `usb-maker-v0.1.0` also makes a draft release with all of them and a `SHA256SUMS` file.

### On this Mac

Needs Rust with both Mac targets, and Node.js (for the Tauri command-line tool, installed into `node_modules/`):

```bash
rustup target add aarch64-apple-darwin x86_64-apple-darwin
```

```bash
scripts/build-macos.sh
```

The `.dmg` and a zipped `.app` land in `dist/`; one app for Apple Silicon and Intel Macs.

### Windows and Linux

These are built on their own systems, which CI does. To build by hand:

- **Windows** (x64 or ARM64 PC, with Rust's MSVC tools and Node.js): `.\scripts\build-windows.ps1`, or `-Arch arm64`.
- **Linux** (x86_64 or aarch64): install the packages listed at the top of `scripts/build-linux.sh`, then run it. Build on the oldest system you want to support; CI uses Ubuntu 22.04.

### Signing and notarising

Without signing, people see the warnings above. When there's money and a decision for it:

- **macOS:** an Apple Developer ID ($99 a year). Set `APPLE_SIGNING_IDENTITY` (and `APPLE_ID`, `APPLE_PASSWORD`, `APPLE_TEAM_ID` to notarise) before `scripts/build-macos.sh`, or the same names plus `APPLE_CERTIFICATE` (the `.p12`, base64) and `APPLE_CERTIFICATE_PASSWORD` as repository secrets for CI. Without them the app is ad-hoc signed.
- **Windows:** set `FERRIX_WINDOWS_SIGN_COMMAND` (a command that signs the file named `%1`), locally or as a repository secret. Options are a code-signing certificate on a token or cloud HSM, Microsoft's Artifact Signing (only for some organisations for now), or SignPath's free signing for open-source projects.

## Testing

None of the tests touch a real disk:

```bash
scripts/test.sh
```

It runs the engine's tests, then writes an image (the newest `out/x86-64-hardware` build, or one you name) and reads it back three ways: to a file standing in for a stick, to a disk image attached as a device on macOS (`hdiutil`, so unmounting, the raw device and ejecting are used too), and from the window itself, which goes through the whole flow on its own and quits.

The pieces it uses, for trying things by hand:

- `FERRIX_USB_TEST_TARGET=/path/file.img` lists that file as a stick named `test`.
- `FERRIX_USB_ALLOW_DISK_IMAGES=1` also lists attached disk images (macOS) and loop devices (Linux).
- `FERRIX_USB_AUTOTEST_IMAGE=/path/image.raw` makes the window go through the flow by itself and quit (exit code 0 when it wrote and checked the test target).
- `FERRIX_THEME="Gray Classic"` picks a theme.
- The command line: `ferrix-usb-maker list`, `inspect IMAGE`, `write IMAGE DISK`. `write` asks you to type the stick's short name, like the window.

To look at the window in a browser, serve `ui/` (`python3 -m http.server -d ui`) and open `index.html?theme=Gel&computer=Windows&go=Confirm`. A stand-in for the engine (`ui/mock.js`) answers with sample sticks; `go` is any screen (Image, Image ready, No stick, Stick, Confirm, Writing, Verifying, Done), `&fail=1` ends on the Problem screen, `&nostick=1` lists no sticks, and `&hold=0.64` stops writing at 64% (`&hold=v0.4` stops the check at 40%). In the app, the stand-in does nothing.

Writing a real stick is for a person to do, with a stick whose contents they don't need.

## Releases (later)

There's no Ferrix release site yet, so the Download card says so. The plan: a small `releases.json` (version, file, size, SHA-256 per architecture) and a `SHA256SUMS` signed with Ferrix's release key (minisign). The app downloads the `.raw.zst`, checks the signature with the public key built into it and the file's fingerprint, then writes it as it unpacks.

## Licences

The fonts in `ui/fonts/` are Inter, IBM Plex Sans, Chivo and Pixelify Sans (SIL Open Font License 1.1) and JetBrains Mono (Apache 2.0, per the Debian package); their notices are next to them.

The pictures in `ui/look/` are Ferrix's own: screenshots of Ferrix (from `docs/images`) and its wallpapers (from `branding/wallpapers`). Three wallpapers are photographs used under the Unsplash License; `ui/look/CREDITS.md` names the photographers.
