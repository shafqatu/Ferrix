# Ferrix Downloads

Ferrix's download manager, designed on the canvas boards *Downloads*,
*Downloads around Ferrix* and *Downloads app icon* (the ring of pieces).

- **Parallel.** A file comes in pieces, each on its own connection, when the
  site allows ranges (HTTP 206): automatic is up to 8 per file and 3 files at
  once (16 connections in all), custom is 1–16 per file and 1–6 files. When a
  piece finishes, its connection takes over the second half of the piece with
  the most left, so connections stay busy to the end. A site that answers
  more connections with 503/429 or refuses them is held to what it took. A
  site without ranges gets one connection, and the row says so.
- **Carries on after a restart.** What arrives is written straight into a
  hidden file beside where the download goes (`.ferrix-download-<id>.part`).
  Every 4 seconds the data is flushed to disk and then the pieces' progress is
  saved (`~/.local/share/ferrix/downloads/state.json`, owner-only), so a
  power cut loses at most a few seconds. At login the session's autostart runs
  `ferrix-downloads --resume`, which starts the background service only when
  downloads are unfinished. Each piece then asks for the rest of its bytes
  with `If-Range` (ETag, else Last-Modified), so a file that changed on its
  site starts over instead of being stitched from two versions. A whole-file
  (no ranges) download can't carry on; it starts over, and the Add sheet says
  so beforehand.
- **Checksums.** From the download page (the Firefox add-on finds a SHA-256 or
  SHA-512 next to the link), from `name.sha256`, `name.sha256sum`,
  `name.sha512`, `SHA256SUMS` or `SHA512SUMS` beside the file, or pasted. A
  file that doesn't match gets its name but no permissions at all (locked):
  it can't be opened or run until the person chooses Download again, Delete
  or Keep it anyway. Files shows it faded as "Locked" and refuses to open it.
- **Where it came from.** Finished files carry `user.xdg.origin.url`,
  `user.xdg.referrer.url`, `user.ferrix.downloaded`, `user.ferrix.via` and
  `user.ferrix.checksum`; Files shows them in its status line ("From
  example.com · today 14:21 · by Firefox · SHA-256 matches").
- **Waiting.** On a metered network (`$XDG_RUNTIME_DIR/ferrix/metered` exists;
  the Network page will write it once it has a Metered switch) downloads wait,
  with Download anyway. On battery they pause below 20%. With set hours they
  wait for them (Start now still works for one). A speed limit is a token
  bucket over all connections.
- **The firewall.** Downloads is a built-in program, so on Standard it goes
  online without a question (on Strict it asks once). It fetches only what the
  person starts, or what Firefox hands over through the bridge; any other app
  that asks (`Request`) gets a Ferrix card, and nothing is fetched (not even a
  size check) until the person says Download.

## Pieces

| | |
|---|---|
| `engine.*` | the queue, pieces, work stealing, retries, waiting, finishing, checksums |
| `worker.*` | one connection: GET with Range/If-Range, redirects by hand (cookies only to their own sites, never https → http), no HTTP/2 |
| `store.*` | the saved list |
| `settings.*`, `conditions.*` | `~/.config/ferrix/downloads.json`; metered, battery, set hours |
| `listmodel.*`, `app.*` | what the window shows |
| `service.*` | D-Bus, notifications, the dock's progress (`com.canonical.Unity.LauncherEntry`) |
| `*.qml` | the window, as on the board |
| `../downloads-firefox/` | the Firefox add-on and its native-messaging bridge |
| `../shell/appprogress.*` | the dock side: progress bars and counts on icons, and apps with progress shown even without a window |

## On the session bus

`org.ferrix.Downloads` at `/org/ferrix/Downloads`:

| method | who | |
|---|---|---|
| `Show()` / `ShowLinks(as)` | anyone | the window; links go into the Add sheet, nothing starts by itself |
| `Resume(b atLogin)` | the session's autostart | carry on; at login it says so in a notification |
| `FirefoxSettings() → a{sv}` | the bridge | `{enabled, minBytes}` |
| `HandOver(a{sv}) → (s, s)` | only `/usr/libexec/ferrix/ferrix-downloads-bridge` whose parent is Firefox | accepted without asking (the person started it in Firefox) |
| `TakeBack(s) → b` | the bridge | "Keep in Firefox" |
| `Request(s url, s name) → s` | any other app | a card asks the person; at most three waiting per app |

The user unit `ferrix-downloads.service` (`Type=dbus`) is started by D-Bus
activation only; it is never enabled. The process quits 10 seconds after it
has no window, no work and no question waiting.

## Tests

```
python3 tests/testserver.py --rate 2      # on any machine the test can reach
tests/run-engine-tests.sh <build>/downloads/ferrix-downloads-fetch http://<host>:8765
```

`ferrix-downloads-fetch` is the engine without its window (not installed). The
test server makes files up from their name, size and version, holds each
connection to a speed cap (MB/s, like a busy or far-away site), and can turn
ranges off, leave out the size, change a file's version, refuse more than N
connections, redirect, and publish right or wrong `SHA256SUMS`.

Measured on the build VM against the server on the Mac (2 MB/s per
connection, 40 MB): one connection 20.0 s, automatic (8) 2.5 s.
