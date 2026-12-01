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

### Measured resource use: desktop vs headless

| Metric (median of 3 runs) | WhatsRey GTK4 GUI | WhatsRey `--cli` |
| --- | ---: | ---: |
| RSS at end of sample | **122.4 MiB** | **17.6 MiB** |
| PSS at end of sample (shared pages counted proportionally) | **50.2 MiB** | **3.8 MiB** |
| Peak RSS since launch | 127.8 MiB | 17.6 MiB |
| CPU, % of one logical core (min–max) | **0.30%** (0.23–1.40%) | **0.30%** (0.27–0.30%) |
| Threads at end of sample | 23 | 1 |
| On-disk executable (same ELF in both modes) | 365.9 KiB | 365.9 KiB |

**Setup:** commit `8a9fa3c`, default `make` build, Ubuntu 24.04.5 x86-64,
Ryzen 5 3500U, GTK 4.14.5, Xvfb at 1280×800×24, `GDK_BACKEND=x11` and
`GSK_RENDERER=cairo`. Three paired launches used separate fresh XDG profiles
and `127.0.0.1 <closed-port>` (append `--cli` for headless). The launcher
ignored `SIGPIPE` for both processes so closed-port retries would not exit.
CPU is the process user+system time delta from `/proc/<pid>/stat` over 30 s,
after a 10 s warm-up. Memory and threads come from `/proc/<pid>/status` and
`/proc/<pid>/smaps_rollup`; Xvfb and helper processes are excluded.
The executable size excludes shared libraries and user data.

This measures an unpaired window and background connection retries, not a
signed-in session, history sync, media, GPU rendering, or Windows.

In a separate **signed-in** live GTK4 GUI observation on the same Linux host
(active chats & contacts, after UI diff/thumbnail-cache updates), `/proc/<pid>/smaps_rollup`
measured **77.7 MiB RSS** (`79,544 kB`), **34.5 MiB PSS** (`35,298 kB`), and
**24.2 MiB Private_Dirty** (`24,768 kB`).

### Reading GNOME System Monitor

A live desktop screenshot showed **52.8 MB** under `Memory` and **4.19% CPU**.
[GNOME System Monitor 46](https://github.com/GNOME/gnome-system-monitor/blob/46.0/src/proctable.cpp#L783-L796)
reports resident minus shared memory in that column, not RSS or PSS. Its CPU
value covers a refresh interval, not the 30-second window above. The screenshot
is a point-in-time observation, not a benchmark result.

### Published memory measurements for other clients

| Client | Published memory | Workload and source |
| --- | ---: | --- |
| WhatsApp Desktop (Windows 11, WebView2) | **562.2 MB** | Before login, Windows Task Manager; [Windows Latest, Nov 2026](https://www.windowslatest.com/2026/11/12/microsoft-wants-native-apps-on-windows-11-but-it-just-praised-whatsapps-web-wrapper-which-still-hits-1-5gb-of-ram-in-a-single-chat/) |
| WhatsApp Web + Chromium | **1,075.4 MiB PSS** | Signed-in and idle, entire dedicated Chromium process tree; [ZapFast project benchmark, Sep 2026](https://zapfast.rocks/benchmarks/) |
| ZapFast 0.13.1 (native Rust client) | **143.1 MiB PSS** | Signed-in and idle, same Linux host and account as the Chromium row; [ZapFast project benchmark, Sep 2026](https://zapfast.rocks/benchmarks/) |
| WhatsApp Web (Chrome tab, active) | **500 MB–1.2 GB+** | Active chat scrolling / media; up to 2–4 GB long-lived ([PC Gamer](https://www.pcgamer.com/), [WinPoin](https://winpoin.com/)) |
| `@whiskeysockets/baileys` (Node.js) | **50–100 MB** | Headless CLI idle (100–500+ MB with in-memory store); `15–30 MB` `node_modules` ([npmjs](https://www.npmjs.com/package/@whiskeysockets/baileys)) |

```mermaid
xychart-beta
    title "Idle PSS Memory on Linux (MiB, lower is better)"
    x-axis ["WhatsRey --cli", "WhatsRey GUI (signed-in)", "WhatsRey GUI (unpaired)", "ZapFast 0.13.1 (Rust)", "WA Web + Chromium"]
    y-axis "PSS (MiB)" 0 --> 1150
    bar [3.8, 34.5, 50.2, 143.1, 1075.4]
```

```mermaid
xychart-beta
    title "Published Idle vs Active RAM (MB, lower is better)"
    x-axis ["WhatsRey --cli", "WhatsRey GUI", "ZapFast Idle", "WA WebView2 Idle", "WA Web Idle", "WA WebView2 Chat"]
    y-axis "RAM (MB)" 0 --> 1600
    bar [17.6, 77.7, 200, 562.2, 1130, 1500]
```

```mermaid
xychart-beta
    title "Executable / Package Footprint (MB, lower is better)"
    x-axis ["WhatsRey ELF", "Baileys node_modules", "WA WebView2 Installer", "WA WebView2 Disk"]
    y-axis "Size (MB)" 0 --> 450
    bar [0.36, 22.5, 115, 400]
```

These are published observations, not a head-to-head test against WhatsRey.
The Chromium total includes the browser, not just the cost of one tab.
Different OSes, session states, process scopes, and counters prevent a direct
ranking or a memory-saving multiplier against WhatsRey.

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
| [Release](.github/workflows/release.yml) | Push tag `vMAJOR.MINOR.PATCH` or `Run workflow` | GitHub Release with all 10 artifacts (9 Linux + 1 Windows) and `SHA256SUMS.txt` |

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
