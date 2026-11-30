# wa-baileys (Native C11 Lightweight PoC)

Implementasi ringan protokol WhatsApp Web Multi-Device menggunakan C11 murni di Ubuntu tanpa runtime Node.js/TypeScript.

## Dependensi

- `gcc` (C11) & `make`
- `libssl-dev` (`libssl`, `libcrypto` OpenSSL 3.x)
- `zlib1g-dev` (`zlib`)
- `libgtk-4-dev` (`gtk4`)

Install di Ubuntu:
```bash
sudo apt update && sudo apt install -y build-essential libssl-dev zlib1g-dev libgtk-4-dev
```

## Arsitektur Modul

- `src/ws_tls.c` / `src/ws_tls.h`: POSIX socket + OpenSSL TLS + client WebSocket RFC 6455 (`wss://web.whatsapp.com:443/ws/chat`).
- `src/pb.c` / `src/pb.h`: Wire encoder/decoder Protobuf minimal untuk `HandshakeMessage` dan `ClientPayload`.
- `src/noise.c` / `src/noise.h`: `Noise_XX_25519_AESGCM_SHA256` (X25519, HKDF-SHA256, AES-256-GCM, framing `WA\x06\x03`).
- `src/wabinary.c` / `src/wabinary.h` / `src/wa_tokens.h`: Encoder/decoder node WABinary (236 single-byte + 4x256 double-byte token) + dukungan dekompresi `zlib`.
- `src/signal_wa.c` / `src/signal_wa.h`: Implementasi Signal X3DH + Double Ratchet (`pkmsg` / `msg`, `AES-256-CBC` + `HMAC-SHA256`) dan encode/decode `WAProto.Message` teks 1-on-1.
- `src/store.c` / `src/store.h`: Penyimpanan lokal kontak (`contacts.tsv`) dan riwayat pesan (`messages.tsv`).
- `src/ui_gtk.c` / `src/ui_gtk.h` / `src/qrcodegen.c`: UI desktop native Ubuntu 2-pane ala WhatsApp (GTK4 + Cairo QR Code generator) dengan daftar kontak di kiri, panel chat di kanan, `+ Chat` (`usync` lookup), Enter-to-send, dan log protokol terlipat (gunakan `--cli` untuk mode terminal).
- `src/main.c`: Entrypoint koneksi, handshake, dump node server, ekstraksi `pair-device` QR payload, handler `pair-success` + simpan/muat `session.bin`, login ulang otomatis, dan ping/pong keepalive.
- `tests/test_core.c`: Unit test round-trip Protobuf (registrasi, login, ADV), Noise crypto, XEdDSA (`EVP_DigestVerify`), dan WABinary.

## Build & Test

```bash
make
make test
```

Menjalankan PoC client:
```bash
./build/wa_baileys
```

## Batasan PoC Saat Ini

- Fokus pada transport WebSocket+TLS, Noise XX handshake, pairing (`pair-device` + `pair-success`), login ulang via `session.bin`, daftar kontak (`usync` + `notify` pushname), dan riwayat chat teks 1-on-1 (`contacts.tsv`, `messages.tsv`, `prekeys.bin`, `sig_*.bin`).
- Belum mencakup dekripsi History Sync blob (`mmg.whatsapp.net` media download), App State Sync (`w:sync:app:state` LTHash), chat grup (`skmsg`), maupun lampiran media.
