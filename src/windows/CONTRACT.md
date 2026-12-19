# Windows apps on Ferrix: how the pieces fit (contract, 11 Dec 2026)

People see **Windows apps**, never "Wine". Wine is named only in the open-source
licences (/usr/share/licenses/ferrix-windows-runtime). User decisions are in
docs/design.md, "Windows apps".

## Runtime (package ferrix-windows-runtime, mkosi/wine, scripts/build-wine.sh)

- `/usr/lib/ferrix/windows/bin/{wine,wineserver,wine-preloader*}`, `lib/wine/<arch>-{unix,windows}/`,
  `share/wine/{mono,gecko}/` (shared installs), x86-64 only: `share/dxvk/{x64,x32}/*.dll`.
- Nothing on PATH. Only `ferrix-windows` (package ferrix, src/windows) starts it.
- Wine 11.16 on both arches; arm64 = Hangover, with FEX for x86_64 and for 32-bit
  programs (`HODLL=libwow64fex.dll`; its own choice for 32-bit, Box64, hangs on a memory fault).
- Ferrix patch 0001: windows whose process has `FERRIX_WINDOWS_APP=<id>` get the
  Wayland app id `ferrix.windows.<id>.<exe name, lower case>` (e.g.
  `ferrix.windows.notepad-plus-plus-3f9a.notepad++.exe`); ordinary captioned
  windows get Ferrix's frame (xdg-decoration), `FERRIX_WINDOWS_FRAME=0` turns that off.

## Per-account data: `~/.local/share/ferrix/windows/` (WIN)

- `bases/<runtime version>/`: the account's own empty Windows drive (a Wine prefix) for
  that runtime, made once by `ferrix-windows prepare` (also on first need), then only
  read: every app's C: drive is an overlay with it underneath. An app keeps the base
  it was made on (`app.json` "base"); after a runtime update its drive is brought up to
  date in its own layer ("runtime"). `.ferrix-base.json` = {"runtime", "made", "arch"}.
  On x86-64 the version ends in `+2`: the drives made before Ferrix 0.9.3 miss their 32-bit
  half (the walls stopped what makes it), so they are made again, once.
- `apps/<id>/`: one per app. `app.json` (below), `upper/` + `work/` (the app's own
  changes: its program files, settings, registry), `icons/<n>.png` (256 px where the
  program has it). `<id>` = `[a-z0-9-]{1,40}`, a slug of the name + 4 hex.
- `apps/<id>/own/<Folder>`: the app's private Documents, Music… for the visible folders it
  may not see (it saves there instead).
- `once/`: scratch drives for Open once, deleted when the program ends.
- The runtime's version: `/usr/lib/ferrix/windows/VERSION`.

app.json:
```json
{"id": "notepad-plus-plus-3f9a", "name": "Notepad++", "publisher": "Notepad++ Team",
 "version": "8.7.1", "kind": "installed" | "kept",
 "made": "2026-12-11T12:00:00Z", "arch": "x86_64" | "i386" | "arm64",
 "source": {"file": "npp.8.7.1.Installer.x64.exe", "sha256": "…", "from": "https://notepad-plus-plus.org/…" },
 "signed": {"state": "good" | "none" | "bad" | "unknown", "signer": "Notepad++", "issuer": "…"},
 "programs": [{"n": 0, "name": "Notepad++", "exe": "C:\\Program Files\\Notepad++\\notepad++.exe",
               "args": "", "icon": "icons/0.png", "desktop": "ferrix-windows-notepad-plus-plus-3f9a-0",
               "wmclass": "ferrix.windows.notepad-plus-plus-3f9a.notepad++.exe",
               "mime": ["text/plain"], "extensions": [".txt", ".log"]}],
 "settings": {"frame": true, "scale": "sharp" | "scaled", "graphics": "auto" | "fast" | "compatible",
              "windows": "10" | "7" | "xp", "network": true,
              "folders": ["Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"],
              "drives": true},
 "size": 123456789}
```

## Apps and dock entries

`~/.local/share/applications/ferrix-windows-<id>-<n>.desktop`:
```
[Desktop Entry]
Type=Application
Name=Notepad++
Comment=<the program's description>
Exec=/usr/bin/ferrix-windows run <id> --program <n> %F
Icon=/home/<you>/.local/share/ferrix/windows/apps/<id>/icons/<n>.png
StartupWMClass=ferrix.windows.<id>.<exe lower case>
Categories=…;
MimeType=…;            (the file types the program registered, when Ferrix knows them)
X-Ferrix-Windows=<id>
X-Ferrix-Installed=windows
```
No box badge: Windows apps look like any other app. The shell matches windows to
entries by `StartupWMClass` (src/shell/apps.cpp `forAppId`).

## `ferrix-windows` (/usr/bin/ferrix-windows)

All output that a GUI reads is JSON: one object per line for long jobs, one
document for queries. Errors: `{"error": "<plain words>", "code": "<word>"}` and exit 1.

- `info FILE` → `{"kind": "exe"|"msi"|"lnk"|"bat"|"msix", "arch", "product", "company", "version",
  "description", "installer": "inno"|"nsis"|"msi"|"installshield"|"squirrel"|"wix"|"7zip"|"portable"|"unknown",
  "signed": {...}, "icon": "<png path in /tmp>", "verdict": "ok"|"refused", "why": "...", "store": null}`
  (the Installer reads the same through src/common/peinfo.h itself).
- `install FILE --sha256 HEX [--into ID] [--name NAME]` and `keep FILE --sha256 HEX [--name NAME]`:
  asks polkit `org.ferrix.software.windows` first (auth_admin, the shell's password card).
  With `--into`, as `run` and `reset`, first finishes a putting back that was left in the middle
  (`ferrix-diary ready`, src/diary/CONTRACT.md); `code` `unfinished`: it can't be, and nothing was done.
  Lines: `{"step": "password"}`, `{"step": "first", "progress": 0.0–1.0}` (only when the
  account's base is made now, once), `{"step": "drive"}`, `{"step": "running"}` (the
  program's own installer windows are up; for keep: copying), `{"step": "apps"}`,
  `{"done": true, "id": ID, "name": NAME, "apps": [{"id": DESKTOP-ID, "name", "icon"}]}`.
  `code`: `password` (refused or cancelled), `checksum`, `cancelled` (installer closed
  without installing anything), `failed`, `runtime` (no runtime in this copy of Ferrix).
- `open FILE [ARGS…]`: Open once, no password, a scratch drive; returns when the program ends.
- `run ID [--program N] [FILE…]`: start an app (the entries' Exec). Files in the visible
  folders are passed as Windows paths (H:\Documents\…).
- `remove ID [--keep-settings]`: no password (the app and its drive are the person's own);
  removes entries, icons, dock pins, the drive. JSON `{"done": true}`.
- `list` → `{"runtime": "11.16-0ferrix7" | null, "base": true|false, "apps": [app.json + {"size", "running"}]}`.
- `set ID KEY VALUE` → `{"done": true, "restart": true|false}` (restart: it runs now; the change
  counts from its next start). Values: `frame`, `network`, `drives`: `true`/`false`;
  `scale`: `sharp`/`scaled`; `graphics`: `auto`/`fast`/`compatible`; `windows`: `10`/`7`/`xp`;
  `folders`: the visible folders it sees, comma-joined (`Documents,Downloads`; empty = none).
- `reset ID`: its settings on its C: drive (its registry, its own user folder: AppData…) go back
  to as they were when it was added (kept in apps/<id>/as-added); its program files and the
  choices on its Control Panel page stay. Refused with code `running` while it runs.
- `prepare` → lines `{"step": "first", "progress"}`, `{"done": true}`.

Units: an entry starts as the shell starts every entry, `app-ferrix-ferrix-windows-<id>-<n>-<digits>`;
walls started for an install are `app-ferrix-ferrix-windows-<id>-0-<digits>`; Open once runs in
`app-ferrix-windows-once-<hex>`. Every process of an app (the walls' too) carries
`FERRIX_WINDOWS_APP=<id>` in its environment.

`FERRIX_WINDOWS_SAMPLE=<json file>` makes `list` answer from that file (pictures
without the runtime: src/windows/sample.json).

## The walls (ferrix-windows-wall, /usr/libexec/ferrix-windows-wall)

Each app runs in a user + mount + IPC namespace of its own: the home folder is an
empty tmpfs with only the app's chosen visible folders and its own drive bound in,
`/run/user/<uid>` holds only Wayland, PipeWire/PulseAudio and ferrix-open's
socket, own /tmp, the system bus and other sockets covered (as ferrix-seal),
Landlock scope, a seccomp filter. Network: through the app firewall; off = own
network namespace. Drives: C: (its drive), H: (home: the visible folders only),
E: (removable drives) when "drives" is on; no Z:. The firewall names the app by
`FERRIX_WINDOWS_APP` in its processes' environment and app.json's name.

Its door: `/run/user/<uid>/ferrix-windows/<id>.door` (SOCK_SEQPACKET, outside the walls,
the person's own processes only). One NUL-separated message:
`S, REPORT(0|1), CWD, NFILES, FILE…("SLOT\tPATH"), ARGV…` → `O, PID` then (REPORT) `X, CODE`,
or `N, WHY`; `K` stops every program of the app; `P` is a ping. Starting the walls while
they run hands the start over through the door, so an app's programs always share one
set of walls (wineserver signals and reads them: one Landlock domain).
Links the app opens: `/usr/libexec/ferrix-windows-link` (the drive's browser) → the walls'
link socket → `ferrix-open url URL` outside (http, https, mailto; 12 a minute).

**An app that falls over** (`crash.h`). For every exception nobody handles, the runtime starts
its own debugger, `winedbg --auto`, beside the failing program and waits for it. Every program
of the app is a child of the walls' keeper, so it sees both end, and sends the porter
`C, FIRST(0|1), FROM, GONE, RUN` (ms): was it the program the person started, when did it
begin, when was it gone, when was the app started. The porter checks these and runs
`ferrix-diary crashed windows:<id> …` (src/diary/CONTRACT.md). Nothing is read from the app.
- So the runtime must keep `winedbg` and its AeDebug entry, and `ShowCrashDialog=0`.
- Not told: programs ended with `K` or by signing out, installers, Open once.
- With `FERRIX_DIARY_CHECKING` in the environment (the start check after a put-back) a fall in
  the first 16 seconds isn't told; the walls then end with 71 instead of 0.

## Who calls what

- Files / desktop icons / ferrix-open: Windows programs (.exe .msi .lnk .bat .msix .appx)
  open in the Installer (`ferrix-installer --install PATH`), as .deb does.
- The Installer: reads the file (peinfo), shows store match / refusal / the card, runs
  `ferrix-windows install|keep|open` and reads its lines.
- The shell: Trash on a `X-Ferrix-Installed=windows` entry → `ferrix-windows remove ID`.
- Control Panel › Software: `ferrix-windows list` (home "Windows"); its page per app
  uses `set`, `reset`, `remove`, "Show its C: drive" (opens WIN/apps/<id>/upper/drive_c in Files).
