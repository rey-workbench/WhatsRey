#include "wa/internal.h"

#include "proto/protobuf/pb.h"
#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <zlib.h>

static int inflate_zlib(const uint8_t *in, size_t in_len, uint8_t **out, size_t *out_len) {
    z_stream zs = {0};
    zs.next_in = (Bytef *)in;
    zs.avail_in = (uInt)in_len;
    if (inflateInit2(&zs, 15 + 32) != Z_OK) return -1;

    size_t cap = in_len * 4 + 4096;
    uint8_t *buf = malloc(cap);
    if (!buf) { inflateEnd(&zs); return -1; }

    for (;;) {
        if (zs.total_out >= cap) {
            if (cap > 128 * 1024 * 1024) { free(buf); inflateEnd(&zs); return -1; }
            cap *= 2;
            uint8_t *nb = realloc(buf, cap);
            if (!nb) { free(buf); inflateEnd(&zs); return -1; }
            buf = nb;
        }
        zs.next_out = buf + zs.total_out;
        zs.avail_out = (uInt)(cap - zs.total_out);
        int rc = inflate(&zs, Z_NO_FLUSH);
        if (rc == Z_STREAM_END) break;
        if (rc != Z_OK) { free(buf); inflateEnd(&zs); return -1; }
    }
    *out = buf;
    *out_len = zs.total_out;
    inflateEnd(&zs);
    return 0;
}

void wa_process_history_sync(const wa_history_notif_t *notif) {
    wa_emit_state("SYNCING", "Sinkronisasi riwayat & kontak...");
    uint8_t *enc = NULL, *gz = NULL, *raw = NULL;
    size_t enc_len = 0, gz_len = 0, raw_len = 0, z_len = 0;
    const uint8_t *z_in = NULL;

    if (notif->inline_payload && notif->inline_len > 0) {
        z_in = notif->inline_payload; z_len = notif->inline_len;
    } else {
        if (tls_http_get("mmg.whatsapp.net", 443, notif->direct_path, &enc, &enc_len) != 0) {
            LOG_E("history", "download failed"); return;
        }
        if (signal_decrypt_media(enc, enc_len, notif->media_key, "WhatsApp History Keys", &gz, &gz_len) != 0) {
            free(enc); LOG_E("history", "decrypt failed"); return;
        }
        free(enc);
        z_in = gz; z_len = gz_len;
    }

    if (inflate_zlib(z_in, z_len, &raw, &raw_len) != 0) {
        free(gz); free(notif->inline_payload);
        LOG_E("history", "inflate failed");
        return;
    }
    free(gz); free(notif->inline_payload);

    size_t pos = 0, convs = 0;
    store_begin_batch();
    while (pos < raw_len) {
        uint64_t tag = 0;
        if (pb_read_varint(raw, raw_len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 15) {
            uint64_t blen = 0;
            if (pb_read_varint(raw, raw_len, &pos, &blen) != 0 || pos + blen > raw_len) break;
            hist_parse_lid_mapping(raw + pos, (size_t)blen);
            pos += (size_t)blen;
        } else if (pb_skip_field(raw, raw_len, &pos, wire) != 0) break;
    }
    pos = 0;
    while (pos < raw_len) {
        uint64_t tag = 0;
        if (pb_read_varint(raw, raw_len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 2 || field == 6)) {
            uint64_t blen = 0;
            if (pb_read_varint(raw, raw_len, &pos, &blen) != 0 || pos + blen > raw_len) break;
            if (field == 2) { hist_parse_conversation(raw + pos, (size_t)blen); convs++; }
            else hist_parse_pushname(raw + pos, (size_t)blen);
            pos += (size_t)blen;
        } else if (pb_skip_field(raw, raw_len, &pos, wire) != 0) break;
    }
    store_end_batch();
    free(raw);

    char msg[64];
    snprintf(msg, sizeof(msg), "history sync: imported %zu chats", convs);
    LOG_I("history", "imported %zu chats", convs); wa_emit_state("CONNECTED", msg); wa_emit_refresh(); wa_prefetch_start();
}
