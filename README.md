<p align="center">
  <img src="assets/hicolor/256x256/apps/com.rey.whatsrey.png" width="96" alt="WhatsRey Icon" />
</p>

<h1 align="center">WhatsRey</h1>

<p align="center">
  Native C11 WhatsApp Multi-Device desktop client for Linux — zero Node.js, zero Electron, built on OpenSSL, zlib, and GTK4 + Cairo.
</p>

<p align="center">
  <img src="assets/image.png" alt="WhatsRey in-app screenshot" width="900" />
</p>

---

## Features

- **Transport & Crypto**: RFC 6455 WebSocket over TLS, Noise `XX_25519_AESGCM_SHA256` multi-frame stream, XEdDSA signatures, and Signal X3DH + Double Ratchet (`pkmsg` / `msg`).
- **Session & Sync**: QR pairing (`vendor/qrcodegen`), atomic `0600` persistence (`session.bin`, `store.bin`, `appstate_keys.bin`), HistorySync decompression & LID/PN merging, and AppState (`critical_unblock_low`) contact names.
- **Live Status**: `<presence>` / `<chatstate>` (`online`, `last seen`, `mengetik...`, `merekam audio...`) and `<ack>` / `<receipt>` overlapping ticks (`✓`, `✓✓` grey, `✓✓` blue).
- **Media & Voice Notes**: `media_conn` + HTTPS MMS upload for images, documents, audio, video, and OGG Opus voice notes (`parecord` / `arecord`), with file-type picker and media preview modal.
- **Native GTK4 + Cairo UI**: WhatsApp Dark 3-column layout, Cairo vector doodle background, live grouped search (`Chat` & `Pesan`), filter chips, and categorized color emoji picker.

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
./build/wa_baileys
./build/wa_baileys --cli
```

## Architecture
```
src/
├── config/          # Single Source of Truth (APP_NAME, APP_ID, WA_VER_*)
├── net/             # POSIX TCP, OpenSSL TLS, HTTPS GET/POST, WebSocket
├── proto/
│   ├── protobuf/    # Wire codec, Noise handshake, ClientPayload, ADV
│   └── wabinary/    # WABinary node codec, zlib decompression, WA tokens
├── crypto/
│   ├── noise/       # X25519, Ed25519/XEdDSA, AES-256-GCM, Noise XX
│   └── signal/      # HKDF, AES-256-CBC, Double Ratchet, media & proto msgs
├── store/           # Thread-safe store.bin, JID merge, presence, Signal keys
├── wa/              # Worker loop, stanza dispatch, handlers, history, appstate, media
└── ui/              # GTK4 theme, window, events, views (rail, sidebar, chat, emoji, attach)
```

## Roadmap

See [TODO.md](TODO.md) for upcoming Baileys-parity items (Group `skmsg`, inbound media rendering, outbound read receipts, message actions, OTP pairing).
