<p align="center">
  <img src="assets/hicolor/256x256/apps/com.rey.whatsrey.png" width="96" alt="WhatsRey Icon" />
</p>

<h1 align="center">WhatsRey</h1>

<p align="center">
  Native C11 WhatsApp Multi-Device desktop client for Linux and Windows — zero Node.js, zero Electron, built on OpenSSL, zlib, LMDB, and GTK4 + Cairo.
</p>

<p align="center">
  <img src="assets/image.png" alt="WhatsRey in-app screenshot" width="900" />
</p>

---

## Features

- **Transport & Crypto**: RFC 6455 WebSocket over TLS, Noise `XX_25519_AESGCM_SHA256` multi-frame stream, XEdDSA signatures, and Signal X3DH + Double Ratchet (`pkmsg` / `msg`).
- **Session & Sync**: QR & phone-number pairing (`vendor/qrcodegen`), single-file LMDB persistence (`whatsrey.mdb`, `0600` on Linux, per-user ACL on Windows), HistorySync decompression & LID/PN merging, and AppState (`critical_unblock_low`) contact names.
- **Live Status**: `<presence>` / `<chatstate>` (`online`, `last seen`, `mengetik...`, `merekam audio...`) and `<ack>` / `<receipt>` overlapping ticks (`✓`, `✓✓` grey, `✓✓` blue).
- **Media & Voice Notes**: `media_conn` + HTTPS MMS upload for images, documents, audio, video, and OGG Opus voice notes (`parecord` / `arecord`), with file-type picker and media preview modal.
- **Native GTK4 + Cairo UI**: WhatsApp Dark 3-column layout, Cairo vector doodle background, live grouped search (`Chat` & `Pesan`), filter chips, and categorized color emoji picker.

## Comparison vs WhatsApp Web, Desktop & Other Clients

> **Measured locally (Linux x86-64):** `build/whatsrey` binary is **366 KB** (`0.36 MB`) and live GTK4 GUI RSS is **~112 MB** (`114,304 KB` with active session & contacts). Competitor numbers are real-world ranges from public benchmarks (WebView2 Desktop: WindowsLatest/WindowsForum; Chrome WA Web: PCGamer/WinPoin; Baileys: npm/GitHub).

```mermaid
xychart-beta
    title "App / Runtime Disk Footprint (MB, lower is better)"
    x-axis ["WhatsRey (C11)", "Baileys + Node", "Chrome (WA Web)", "WA Desktop (WebView2)"]
    y-axis "Disk Size (MB)" 0 --> 450
    bar [0.36, 110, 350, 400]
```

```mermaid
xychart-beta
    title "Idle RAM Footprint (MB, lower is better)"
    x-axis ["Baileys (CLI only)", "WhatsRey (GTK4 GUI)", "WA Web (1 Tab)", "WA Desktop (WebView2)"]
    y-axis "RAM (MB)" 0 --> 500
    bar [75, 112, 350, 425]
```

| Aspect | WhatsRey | Baileys (Node.js) | WhatsApp Web (Chrome) | WA Desktop (WebView2) |
| --- | --- | --- | --- | --- |
| **Runtime** | Native C11 binary | Node.js V8 | Browser JS engine | Edge WebView2 (Chromium) |
| **Disk / Install** | **366 KB** binary (uses system GTK4/OpenSSL/LMDB) | **15–30 MB** `node_modules` + ~90 MB Node | ~300–400 MB (Chrome) | **~80–150 MB** pkg / **300–500 MB** on disk |
| **Idle RAM** | **~112 MB** (live GTK4 GUI RSS) | **50–100 MB** (headless CLI) | **300–400 MB** (fresh tab) | **300–550 MB** (idle) / **600–800 MB** bg |
| **Active RAM** | Low, bounded (`STORE_MAX_*`, LMDB `mmap`) | 100–500+ MB (with store) | 500 MB–1.2+ GB (up to 2–4 GB) | 1.2–2+ GB |
| **Storage Engine** | **LMDB** (`whatsrey.mdb`, `mmap`) | JSON / custom store | IndexedDB | IndexedDB + WebView cache |
| **Native UI** | GTK4 + Cairo (3-column) | Headless (CLI / API only) | Web DOM | WebView2 DOM wrapper |
| **Linux / Windows** | Native `.tar.gz` & `.exe` | Cross-platform CLI | Browser | Windows/macOS only (no Linux) |

## Quick Start

Install system dependencies (`apt`, `dnf`, `pacman`, `zypper`, `apk`):

```sh
make deps
```

Build and run all test suites (`unit`, `integration`, `e2e`):

```sh
make clean && make && make test
```

Run desktop client (with file-watch auto-rebuild) or headless CLI mode:

```sh
make run
# or directly (will change the commands):
./build/whatsrey
./build/whatsrey --cli
```

## Builds and Releases

| GitHub Actions workflow | Trigger | Output (x86-64) |
| --- | --- | --- |
| [Linux](.github/workflows/linux.yml) | PR/push to `main`, manual | `.tar.gz` for Ubuntu 24.04, Debian 13, Fedora 43, Arch, and Alpine 3.23 |
| [Windows](.github/workflows/windows.yml) | PR/push to `main`, manual | Native Windows 10/11 `.exe` installer (no WSL or MSYS2 needed to run) |
| [Release](.github/workflows/release.yml) | Push tag `vMAJOR.MINOR.PATCH` | GitHub Release with all six artifacts and `SHA256SUMS.txt`, only if both build workflows pass |

- Both platforms run the line limit audit and unit, integration, and local E2E tests.
  They do not pair with a live WhatsApp account.
- Linux archives are distro-specific; unpack and run from the extracted directory.
  Install the distro's GTK4, Cairo, OpenSSL and zlib runtime packages first.
- The Windows installer is unsigned, installs per user and adds a Start menu shortcut.
  Uninstall leaves session and chat data in `%LOCALAPPDATA%\wa_baileys` intact.
  When the updater launches the Windows installer, it logs the target release tag.
  Microphone recording currently requires Linux; file attachments remain available.
  The installer includes the version list and licenses from its redistributed [MSYS2 packages](https://packages.msys2.org/).
- To build on Windows, open an MSYS2 UCRT64 shell, install the packages listed in
  the Windows workflow, and run `bash .github/scripts/windows.sh`.

## Architecture
```
src/
├── config/          # Single Source of Truth (APP_NAME, APP_ID, WA_VER_*)
├── net/             # POSIX/Winsock TCP, OpenSSL TLS, HTTPS, WebSocket
├── proto/
│   ├── protobuf/    # Wire codec, Noise handshake, ClientPayload, ADV
│   └── wabinary/    # WABinary node codec, zlib decompression, WA tokens
├── crypto/
│   ├── noise/       # X25519, Ed25519/XEdDSA, AES-256-GCM, Noise XX
│   └── signal/      # HKDF, AES-256-CBC, Double Ratchet, media & proto msgs
├── store/           # LMDB persistence (db/), chat state (chat/), Signal/auth (session/)
├── wa/              # Worker loop, stanza dispatch, handlers, history, appstate, media
└── ui/              # GTK4 theme, window, events, views (rail, sidebar, chat, emoji, attach)
```

## Roadmap

See [TODO.md](TODO.md) for upcoming Baileys-parity items (Group `skmsg`, inbound media rendering, outbound read receipts, message actions, OTP pairing).
