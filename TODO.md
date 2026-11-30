# TODO — WhatsRey (Baileys Parity Roadmap)

- [x] **Group E2EE (`skmsg` / SenderKey)** & `groupMetadata` IQ — dekripsi/enkripsi pesan grup `@g.us` dan resolve nama/member grup.
- [x] **Inbound Media Download & Render** — download + dekripsi `imageMessage`, `audioMessage` (PTT), `documentMessage`, `videoMessage` masuk, plus render thumbnail/player di UI.
- [x] **Outbound Read Receipts & Chatstate** — kirim `<receipt type="read">` saat buka chat dan `<chatstate><composing/></chatstate>` saat mengetik.
- [x] **Message Actions** — Reply (`contextInfo.quotedMessage`), Reaction (`reactionMessage`), Edit, dan Delete (`protocolMessage.REVOKE`).
- [x] **Unread Count & Sync** — hitung unread per chat dari HistorySync/pesan masuk dan tampilkan badge di sidebar + rail.
- [x] **Pairing Code (OTP)** — login alternatif pakai kode 8 digit nomor HP selain scan QR.
- [x] **Multi-Device Outgoing Fan-out** — enkripsi pesan keluar ke semua device JID penerima (`usync` device list), bukan hanya primary `:0`.
