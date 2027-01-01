<p align="center">
  <img src="assets/hicolor/256x256/apps/com.rey.whatsrey.png" width="96" alt="WhatsRey Icon" />
</p>

<h1 align="center">WhatsRey</h1>

<p align="center">
  Native C11 WhatsApp Multi-Device desktop client for Linux and Windows — zero Node.js, zero Electron, built on OpenSSL, zlib, LMDB, and GTK4 + Cairo.
</p>

<p align="center">
  <img src="docs/screenshots/chat.jpg" alt="WhatsRey chat window" width="900" />
</p>

## Screenshots

> Design mockups of the current UI, not captured from a running build.

| Context menu | Contact info |
| --- | --- |
| <img src="docs/screenshots/context-menu.jpg" alt="Message context menu" /> | <img src="docs/screenshots/contact-info.jpg" alt="Contact info drawer" /> |

<p align="center">
  <img src="docs/screenshots/settings.jpg" alt="Settings" width="640" />
</p>

---

## Features

- **Transport & Crypto**: RFC 6455 WebSocket over TLS, Noise `XX_25519_AESGCM_SHA256` multi-frame stream, XEdDSA signatures, and Signal X3DH + Double Ratchet (`pkmsg` / `msg`).
- **Session & Sync**: QR & phone-number pairing (`vendor/qrcodegen`), single-file LMDB persistence (`whatsrey.mdb`, `0600` on Linux, per-user ACL on Windows), HistorySync decompression & LID/PN merging, and AppState (`critical_unblock_low`) contact names.
- **Live Status**: `<presence>` / `<chatstate>` (`online`, `last seen`, `mengetik...`, `merekam audio...`) and `<ack>` / `<receipt>` overlapping ticks (`✓`, `✓✓` grey, `✓✓` blue).
- **Media & Voice Notes**: `media_conn` + HTTPS MMS upload for images, documents, audio, video, and OGG Opus voice notes (`parecord` / `arecord`), with file-type picker and media preview modal.
- **Native GTK4 + Cairo UI**: WhatsApp Dark 3-column layout, Cairo vector doodle background, live grouped search (`Chat` & `Pesan`), filter chips, and categorized color emoji picker.

## Benchmark

| Metric (median of 3 unpaired runs) | WhatsRey GTK4 GUI | WhatsRey `--cli` |
| --- | ---: | ---: |
| RSS at end of sample | **122.4 MiB** | **17.6 MiB** |
| PSS at end of sample (shared pages counted proportionally) | **50.2 MiB** | **3.8 MiB** |
| Peak RSS since launch | 127.8 MiB | 17.6 MiB |
| CPU, % of one logical core (min–max) | **0.30%** (0.23–1.40%) | **0.30%** (0.27–0.30%) |
| Threads at end of sample | 23 | 1 |
| On-disk executable (same ELF in both modes) | **365.9 KiB** | **365.9 KiB** |

> **Signed-in live GTK4 GUI** (active chats & contacts after UI diff & thumbnail-cache updates): **77.7 MiB RSS** (`79,544 kB`), **34.5 MiB PSS** (`35,298 kB`), and **24.2 MiB Private_Dirty** (`24,768 kB`) via `/proc/<pid>/smaps_rollup`.

```mermaid
xychart-beta
    title "WhatsRey Resource Footprint (MiB, lower is better)"
    x-axis ["ELF Binary", "--cli PSS", "GUI Signed-in PSS", "GUI Unpaired PSS", "GUI Signed-in RSS"]
    y-axis "MiB" 0 --> 90
    bar [0.36, 3.8, 34.5, 50.2, 77.7]
```

**Setup:** Ubuntu 24.04.5 x86-64, Ryzen 5 3500U, GTK 4.14.5 (`GDK_BACKEND=x11`, `GSK_RENDERER=cairo`, 30 s window after 10 s warm-up for unpaired runs; `/proc/<pid>/status` & `smaps_rollup`; excludes shared libraries & user data).

### Comparison with Similar WhatsApp Clients

> Published figures below come from each project's benchmarks and tech-press measurements (different hosts, OSes, and measurement scopes — treat as order-of-magnitude reference rather than a single-machine head-to-head).

| Client | Stack | UI | Binary / Package | Idle RAM | Active / Peak | Source |
| --- | --- | --- | ---: | ---: | ---: | --- |
| **WhatsRey** | C11 + GTK4 + LMDB | Native GUI & `--cli` | **365.9 KiB** ELF | **3.8 MiB PSS** (CLI) / **34.5 MiB PSS** (GUI) | 77.7 MiB RSS (GUI) | Measured above |
| **whatsmeow** | Go | Headless / library | 15–30 MB | 10–20 MB (core) | 50–80 MB (wrappers) | [whatsmeow](https://github.com/tulir/whatsmeow) |
| **nchat** | C++ + Go bridge | Terminal TUI | 5–15 MB | 15–40 MB | — | [nchat](https://github.com/d99kris/nchat) |
| **Baileys** | Node.js / TS | Headless / API | 15–30 MB (`node_modules`) | 50–100 MB | 100–500+ MB | [npmjs](https://www.npmjs.com/package/@whiskeysockets/baileys) |
| **ZapFast 0.13.1** | Rust + egui | Native GUI | — | **143.1 MiB PSS** (~200 MB) | — | [ZapFast](https://zapfast.rocks/benchmarks/) |
| **ZapZap / Altus** | QtWebEngine / Electron | Web wrapper | — | 300–600 MB | 1–2+ GB | [ZapZap](https://github.com/rafatosta/zapzap), [Altus](https://github.com/amanharwara/altus) |
| **WA Desktop (Win 11)** | Edge WebView2 | Web wrapper | ~80–150 MB pkg | **562.2 MB** | **1.5+ GB** | [Windows Latest](https://www.windowslatest.com/2026/11/12/microsoft-wants-native-apps-on-windows-11-but-it-just-praised-whatsapps-web-wrapper-which-still-hits-1-5gb-of-ram-in-a-single-chat/) |
| **WA Web (Chromium)** | Chromium + JS | Browser tab | ~350 MB browser | **1,075.4 MiB PSS** | 1.2–4 GB | [ZapFast](https://zapfast.rocks/benchmarks/), [PC Gamer](https://www.pcgamer.com/) |

```mermaid
xychart-beta
    title "Idle RAM Across WhatsApp Clients (MB, lower is better)"
    x-axis ["WhatsRey CLI", "whatsmeow", "nchat TUI", "WhatsRey GUI", "Baileys", "ZapFast", "ZapZap/Altus", "WA WebView2", "WA Web"]
    y-axis "Idle RAM (MB)" 0 --> 1200
    bar [17.6, 15, 27, 77.7, 75, 143.1, 450, 562.2, 1075.4]
```

```mermaid
xychart-beta
    title "Executable / Package Size Comparison (MB, lower is better)"
    x-axis ["WhatsRey ELF", "nchat binary", "whatsmeow binary", "Baileys node_modules", "WA WebView2 pkg", "Chromium"]
    y-axis "Size (MB)" 0 --> 400
    bar [0.36, 10, 22, 22.5, 115, 350]
```

## Installation

Download prebuilt binaries from [GitHub Releases](https://github.com/rey-workbench/ubuntu-whatsapp/releases):

### Windows 10/11 (`.exe` installer)
1. Download `whatsrey-windows-x86_64-setup.exe`.
2. Run the installer (per-user install, creates a Start menu shortcut; no WSL or MSYS2 needed).

### Linux (`.deb`, `.rpm`, `.AppImage`, `.tar.gz`)

- **Debian, Ubuntu, Linux Mint, Pop!_OS, Kali, Zorin, elementary, MX, antiX (`.deb`):**
  ```sh
  sudo apt install ./whatsrey-linux-ubuntu-24.04-x86_64.deb
  # or debian-13: sudo apt install ./whatsrey-linux-debian-13-x86_64.deb
  ```
- **Fedora, RHEL, Rocky Linux, AlmaLinux (`.rpm`):**
  ```sh
  sudo dnf install ./whatsrey-linux-fedora-43-x86_64.rpm
  ```
- **Universal Linux (`.AppImage`):**
  ```sh
  chmod +x whatsrey-linux-x86_64.AppImage
  ./whatsrey-linux-x86_64.AppImage
  ```
- **Portable `.tar.gz` — install runtime libraries per distro:**
  - **Debian / Ubuntu / Mint / Pop!_OS / Kali / Zorin / elementary / MX / antiX:** `sudo apt install -y libgtk-4-1 liblmdb0 libssl3 zlib1g fonts-noto-color-emoji`
  - **Fedora / RHEL / Rocky / AlmaLinux:** `sudo dnf install -y gtk4 lmdb-libs openssl-libs zlib-ng-compat google-noto-emoji-color-fonts`
  - **openSUSE:** `sudo zypper install -y libgtk-4-1 liblmdb0 libopenssl3 libz1 noto-coloremoji-fonts`
  - **Arch Linux / Manjaro / EndeavourOS / Garuda / SteamOS:** `sudo pacman -S --needed gtk4 lmdb openssl zlib noto-fonts-emoji`
  - **Gentoo:** `sudo emerge gui-libs/gtk dev-db/lmdb dev-libs/openssl sys-libs/zlib`
  - **Void Linux:** `sudo xbps-install -Sy gtk4 lmdb openssl zlib noto-fonts-emoji`
  - **NixOS:** `nix-env -iA nixpkgs.gtk4 nixpkgs.lmdb nixpkgs.openssl nixpkgs.zlib` (or add to `environment.systemPackages` in `/etc/nixos/configuration.nix`)
  - **Solus:** `sudo eopkg install -y libgtk-4 lmdb openssl zlib`
  - **Alpine Linux:** `sudo apk add gtk4.0 lmdb libssl3 zlib font-noto-emoji`

  Extract and launch:
  ```sh
  tar -xzf whatsrey-linux-*-x86_64.tar.gz
  cd whatsrey-linux-*-x86_64
  ./whatsrey        # GTK4 desktop GUI
  ./whatsrey --cli  # headless CLI mode
  ```

## Quick Start (Build from Source)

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
| [Linux](.github/workflows/linux.yml) | PR/push to `main`, manual | `.tar.gz` (5 distros), `.deb` (Ubuntu/Debian), `.rpm` (Fedora), `.AppImage` |
| [Windows](.github/workflows/windows.yml) | PR/push to `main`, manual | Native Windows 10/11 `.exe` installer (no WSL or MSYS2 needed to run) |
| [Release](.github/workflows/release.yml) | Push to `main`, push tag `v*`, or `Run workflow` | Auto-bumps patch tag (`v0.1.x`) and publishes GitHub Release with all 10 artifacts + `SHA256SUMS.txt` |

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
