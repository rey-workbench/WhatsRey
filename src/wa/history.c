#include "wa.h"

#include "proto/pb.h"
#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static int skip_field(const uint8_t *buf, size_t len, size_t *pos, uint8_t wire) {
    if (wire == 0) {
        uint64_t v = 0;
        return pb_read_varint(buf, len, pos, &v);
    }
    if (wire == 1) {
        if (*pos + 8 > len) return -1;
        *pos += 8;
        return 0;
    }
    if (wire == 2) {
        uint64_t blen = 0;
        if (pb_read_varint(buf, len, pos, &blen) != 0 || *pos + blen > len) return -1;
        *pos += (size_t)blen;
        return 0;
    }
    if (wire == 5) {
        if (*pos + 4 > len) return -1;
        *pos += 4;
        return 0;
    }
    return -1;
}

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

static void parse_msg_key(const uint8_t *buf, size_t len, char *jid, size_t jcap, int *from_me) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 1) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            size_t n = (size_t)blen < jcap - 1 ? (size_t)blen : jcap - 1;
            memcpy(jid, buf + pos, n);
            jid[n] = '\0';
            pos += (size_t)blen;
        } else if (wire == 0 && field == 2) {
            uint64_t v = 0;
            if (pb_read_varint(buf, len, &pos, &v) != 0) break;
            *from_me = v != 0;
        } else if (skip_field(buf, len, &pos, wire) != 0) break;
    }
}

#define LID_MAP_MAX 512

typedef struct {
    char lid[64];
    char pn[64];
} lid_map_entry_t;

static lid_map_entry_t g_lid_map[LID_MAP_MAX];
static size_t g_lid_map_cnt = 0;

static void lid_map_add(const char *lid, const char *pn) {
    if (!lid[0] || !pn[0] || g_lid_map_cnt >= LID_MAP_MAX) return;
    snprintf(g_lid_map[g_lid_map_cnt].lid, 64, "%s", lid);
    snprintf(g_lid_map[g_lid_map_cnt].pn, 64, "%s", pn);
    g_lid_map_cnt++;
}

static const char *resolve_jid(const char *jid) {
    if (!jid || !strstr(jid, "@lid")) return jid;
    for (size_t i = 0; i < g_lid_map_cnt; ++i) {
        if (strcmp(g_lid_map[i].lid, jid) == 0) return g_lid_map[i].pn;
    }
    return jid;
}

static int is_ignored_jid(const char *jid) {
    return !jid || !jid[0] ||
           strcmp(jid, "0@s.whatsapp.net") == 0 ||
           strcmp(jid, "status@broadcast") == 0;
}

static void parse_web_msg(const uint8_t *buf, size_t len, const char *conv_jid) {
    char jid[128] = {0}, text[512] = {0}, push[128] = {0};
    int from_me = 0, has_text = 0;
    int64_t ts = 0;
    snprintf(jid, sizeof(jid), "%s", conv_jid);

    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 1) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            parse_msg_key(buf + pos, (size_t)blen, jid, sizeof(jid), &from_me);
            pos += (size_t)blen;
        } else if (wire == 2 && field == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            if (signal_decode_msg_pb_raw(buf + pos, (size_t)blen, text, sizeof(text)) == 0)
                has_text = 1;
            pos += (size_t)blen;
        } else if (wire == 2 && field == 26) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            size_t n = (size_t)blen < sizeof(push) - 1 ? (size_t)blen : sizeof(push) - 1;
            memcpy(push, buf + pos, n);
            push[n] = '\0';
            pos += (size_t)blen;
        } else if (wire == 0 && field == 3) {
            uint64_t v = 0;
            if (pb_read_varint(buf, len, &pos, &v) != 0) break;
            ts = (int64_t)v;
        } else if (skip_field(buf, len, &pos, wire) != 0) break;
    }
    const char *rjid = resolve_jid(jid);
    if (is_ignored_jid(rjid)) return;
    if (!from_me && push[0]) store_upsert_contact(rjid, push);
    if (has_text) store_add_message(rjid, from_me, ts, text);
}

static void parse_conv_msg_wrap(const uint8_t *buf, size_t len, const char *conv_jid) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 1) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            parse_web_msg(buf + pos, (size_t)blen, conv_jid);
            pos += (size_t)blen;
        } else if (skip_field(buf, len, &pos, wire) != 0) break;
    }
}

static void parse_conversation(const uint8_t *buf, size_t len) {
    char jid[128] = {0}, pn[128] = {0}, name[128] = {0};
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 38)) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? jid : pn;
            size_t cap = (field == 1) ? sizeof(jid) : sizeof(pn);
            size_t n = (size_t)blen < cap - 1 ? (size_t)blen : cap - 1;
            memcpy(dst, buf + pos, n);
            dst[n] = '\0';
            pos += (size_t)blen;
        } else if (wire == 2 && (field == 25 || field == 26)) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            if (!name[0]) {
                size_t n = (size_t)blen < sizeof(name) - 1 ? (size_t)blen : sizeof(name) - 1;
                memcpy(name, buf + pos, n);
                name[n] = '\0';
            }
            pos += (size_t)blen;
        } else if (skip_field(buf, len, &pos, wire) != 0) break;
    }
    if (jid[0] && pn[0]) lid_map_add(jid, pn);
    const char *rjid = pn[0] ? pn : resolve_jid(jid);
    if (is_ignored_jid(rjid)) return;
    store_upsert_contact(rjid, name[0] ? name : NULL);

    pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            parse_conv_msg_wrap(buf + pos, (size_t)blen, rjid);
            pos += (size_t)blen;
        } else if (skip_field(buf, len, &pos, wire) != 0) break;
    }
}

static void parse_lid_mapping(const uint8_t *buf, size_t len) {
    char pn[64] = {0}, lid[64] = {0};
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 2)) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? pn : lid;
            size_t n = (size_t)blen < 63 ? (size_t)blen : 63;
            memcpy(dst, buf + pos, n);
            dst[n] = '\0';
            pos += (size_t)blen;
        } else if (skip_field(buf, len, &pos, wire) != 0) break;
    }
    lid_map_add(lid, pn);
}

static void parse_pushname(const uint8_t *buf, size_t len) {
    char jid[128] = {0}, name[128] = {0};
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 2)) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? jid : name;
            size_t cap = (field == 1) ? sizeof(jid) : sizeof(name);
            size_t n = (size_t)blen < cap - 1 ? (size_t)blen : cap - 1;
            memcpy(dst, buf + pos, n);
            dst[n] = '\0';
            pos += (size_t)blen;
        } else if (skip_field(buf, len, &pos, wire) != 0) break;
    }
    const char *rjid = resolve_jid(jid);
    if (!is_ignored_jid(rjid) && name[0]) store_upsert_contact(rjid, name);
}

void wa_process_history_sync(const wa_history_notif_t *notif) {
    wa_emit_state("SYNCING", "Sinkronisasi riwayat & kontak...");
    uint8_t *enc = NULL, *gz = NULL, *raw = NULL;
    size_t enc_len = 0, gz_len = 0, raw_len = 0;
    const uint8_t *z_in = NULL;
    size_t z_len = 0;

    if (notif->inline_payload && notif->inline_len > 0) {
        z_in = notif->inline_payload;
        z_len = notif->inline_len;
    } else {
        if (tls_http_get("mmg.whatsapp.net", 443, notif->direct_path, &enc, &enc_len) != 0) {
            wa_emit_log("history sync: download failed");
            return;
        }
        if (signal_decrypt_media(enc, enc_len, notif->media_key, "WhatsApp History Keys", &gz, &gz_len) != 0) {
            free(enc);
            wa_emit_log("history sync: decrypt failed");
            return;
        }
        free(enc);
        z_in = gz;
        z_len = gz_len;
    }

    if (inflate_zlib(z_in, z_len, &raw, &raw_len) != 0) {
        free(gz);
        free(notif->inline_payload);
        wa_emit_log("history sync: inflate failed");
        return;
    }
    free(gz);
    free(notif->inline_payload);

    size_t pos = 0, convs = 0;
    /* Pass 1: LID->PN mappings */
    while (pos < raw_len) {
        uint64_t tag = 0;
        if (pb_read_varint(raw, raw_len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 7) {
            uint64_t blen = 0;
            if (pb_read_varint(raw, raw_len, &pos, &blen) != 0 || pos + blen > raw_len) break;
            parse_lid_mapping(raw + pos, (size_t)blen);
            pos += (size_t)blen;
        } else if (skip_field(raw, raw_len, &pos, wire) != 0) break;
    }
    /* Pass 2: conversations & pushnames */
    pos = 0;
    while (pos < raw_len) {
        uint64_t tag = 0;
        if (pb_read_varint(raw, raw_len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 2 || field == 6)) {
            uint64_t blen = 0;
            if (pb_read_varint(raw, raw_len, &pos, &blen) != 0 || pos + blen > raw_len) break;
            if (field == 2) { parse_conversation(raw + pos, (size_t)blen); convs++; }
            else parse_pushname(raw + pos, (size_t)blen);
            pos += (size_t)blen;
        } else if (skip_field(raw, raw_len, &pos, wire) != 0) break;
    }
    free(raw);

    char msg[64];
    snprintf(msg, sizeof(msg), "history sync: imported %zu chats", convs);
    printf("%s\n", msg);
    wa_emit_log(msg);
    wa_emit_state("CONNECTED", msg);
    wa_emit_refresh();
}
