# AGENTS.md — WhatsRey (Native C11 WhatsApp Client)

## 1. Core Stack & Vendor Policy
- **Language**: Native C11 (`-std=c11 -O2 -Wall -Wextra -Werror -fstack-protector-strong -D_FORTIFY_SOURCE=2`).
- **System libraries only**: `openssl`, `zlib`, `pthread`, `gtk4`, `cairo`, `lmdb` (+ native Linux audio `parecord`/`arecord` for PTT).
- **Zero new vendor dependencies** without explicit user confirmation. Only `vendor/qrcodegen.{c,h}` is vendored.

## 2. Hard File Size Limit (<= 100 Lines)
- Every first-party file under `src/`, `tests/`, and `Makefile` MUST be **<= 100 lines**.
- Exceptions: static protocol dictionary `src/proto/wabinary/tokens_table.h` and `vendor/`.
- When a file approaches 100 lines, split by responsibility into cohesive modules; never compress readability into unreadable one-liners.
- Audit command:
  ```sh
  find src tests -type f \( -name '*.c' -o -name '*.h' \) ! -name tokens_table.h | xargs awk 'ENDFILE{if(FNR>100) print FNR, FILENAME}' Makefile
  ```

## 3. Directory Structure & Naming Convention
- Folder = domain/module; file = `<concern>.c` (no redundant folder prefix inside its own folder).
- `<module>.h` = public module API; `internal.h` = module-private declarations.
```
src/
├── main.c
├── config/          # app.h (Single Source of Truth: APP_NAME, APP_ID, WA_DEFAULT_*, WA_VER_*)
├── net/             # net.h, internal.h, tls.c, http.c, ws_client.c, ws_frame.c
├── proto/
│   ├── protobuf/    # pb.h, wire.c, handshake.c, payload_login.c, payload_reg.c, adv.c
│   └── wabinary/    # wabinary.h, internal.h, tokens_table.h, tokens.c, node.c, decode_*.c, encode.c
├── crypto/
│   ├── noise/       # noise.h, internal.h, dh.c, ed_math.c, xeddsa.c, gcm.c, state.c, frame.c, handshake.c
│   └── signal/      # signal.h, internal.h, kdf.c, cbc.c, outbound.c, encrypt.c, decrypt.c, pkmsg.c, text.c, history.c, media_enc.c, media_pb.c
├── store/
│   ├── store.h, session.h, internal.h
│   ├── db/          # lmdb.c, path.c, file.c, log.c
│   ├── chat/        # io.c, contacts.c, messages.c, actions.c, merge.c, presence.c, book.c
│   └── session/     # io.c, prekeys.c
├── wa/
│   ├── wa.h, internal.h
│   ├── core/        # worker.c, loop.c, dispatch.c, events.c, outbox.c
│   ├── handlers/    # pair.c, rx_msg.c, tx_msg.c, rx_iq.c, rx_pp.c, rx_presence.c, rx_receipt.c, group.c, group_meta.c
│   ├── history/     # lid.c, conv.c, sync.c
│   ├── appstate/    # store.c, keys.c, sync.c
│   └── media/       # conn.c, send.c
└── ui/
    ├── ui.h, internal.h, theme.c, window.c, events.c, actions.c
    └── views/       # rail.c, sidebar.c, contacts.c, search.c, chat_header.c, chat_bg.c, chat_view.c, bubble.c, format.c, composer.c, emoji.c, attach.c, media_preview.c, media_ui.c
```

## 4. Single Source of Truth & Separation of Concerns
- **Global config**: Always define app name, app ID, data dir, endpoints, and WA version in `src/config/app.h`. Never hardcode them in UI/proto/store files.
- **Shared utilities**: Reuse `store_jid_path()` (`src/store/io.c`), `pb_skip_field()` (`src/proto/protobuf/wire.c`), `wab_*_token()` (`src/proto/wabinary/tokens.c`), and `ui_fmt_contact_time()` (`src/ui/views/contacts.c`).
- **UI/Protocol boundary**: UI never touches sockets/Noise/Signal directly; communicate only via callbacks (`ui_gtk_set_*_cb`) and thread-safe `g_idle_add` events (`src/ui/events.c`).

## 5. Protocol & Security Hygiene
- Mirror **WhiskeySockets/Baileys** semantics for WhatsApp MD (Noise XX multi-frame buffer, Signal Double Ratchet, HistorySync LID/PN merge, AppState `critical_unblock_low`, `<presence>`/`<chatstate>`, `<ack>`/`<receipt>` ticks, `media_conn` + MMS).
- Persist sensitive state (`whatsrey.mdb`) with mode `0600`.
- Zero sensitive memory with `OPENSSL_cleanse()` on teardown.
- Preserve backwards compatibility or auto-migrate `store.bin` versions so code changes do not force QR re-scan.

## 6. UI Guidelines (GTK4 + Cairo)
- Match WhatsApp Dark palette (`#111b21`, `#161717`, `#0b141a`, `#242626`, `#144d37`, `#25d366`, `#53bdeb`).
- Never set `hexpand`/`vexpand = TRUE` on child icons inside fixed-size avatar containers.
- Guard `GtkListBox` `row-selected` during list rebuilds (`g_ui.rendering_contacts`) and restore `active_jid` selection.
- Draw custom vector graphics (QR, chat doodle bg, overlapping read ticks) natively with Cairo.

## 7. Mandatory Verification Gate
Before claiming any task complete:
1. Line-count audit returns **0 files > 100 lines**.
2. `make clean && make && make test` exits `0` with **zero compiler warnings** and all 3 suites (`unit`, `integration`, `e2e`) passing.
