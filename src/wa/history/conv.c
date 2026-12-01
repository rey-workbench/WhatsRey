#include "wa/internal.h"
#include "proto/protobuf/pb.h"
#include "store/store.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static void parse_msg_key(const uint8_t *buf, size_t len, char *jid, size_t jcap,
                          char *mid, size_t mcap, char *part, size_t pcap, int *from_me) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0, blen = 0, v = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3); uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 3 || field == 4)) {
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? jid : (field == 3) ? mid : part;
            size_t cap = (field == 1) ? jcap : (field == 3) ? mcap : pcap;
            size_t n = (size_t)blen < cap - 1 ? (size_t)blen : cap - 1;
            memcpy(dst, buf + pos, n); dst[n] = '\0'; pos += (size_t)blen;
        } else if (wire == 0 && field == 2) {
            if (pb_read_varint(buf, len, &pos, &v) != 0) break;
            *from_me = v != 0;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
}

static int g_hist_img_dl = 0;

static void parse_web_msg(const uint8_t *buf, size_t len, const char *conv_jid) {
    char jid[128] = {0}, mid[64] = {0}, part[128] = {0}, text[2048] = {0}, push[128] = {0};
    int from_me = 0, has_text = 0, has_media = 0, status = 0; int64_t ts = 0; wa_media_desc_t md = {0};
    snprintf(jid, sizeof(jid), "%s", conv_jid); size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0, blen = 0, v = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3); uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 2 || field == 5 || field == 26)) {
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            if (field == 1) parse_msg_key(buf + pos, (size_t)blen, jid, sizeof(jid), mid, sizeof(mid), part, sizeof(part), &from_me);
            else if (field == 2) {
                has_text = (signal_decode_msg_pb_raw(buf + pos, (size_t)blen, text, sizeof(text)) == 0);
                has_media = (signal_extract_media_msg_raw(buf + pos, (size_t)blen, &md) == 0);
            } else {
                char *dst = (field == 5) ? part : push; size_t cap = 128;
                size_t n = (size_t)blen < cap - 1 ? (size_t)blen : cap - 1;
                memcpy(dst, buf + pos, n); dst[n] = '\0';
            }
            pos += (size_t)blen;
        } else if (wire == 0 && (field == 3 || field == 4)) {
            if (pb_read_varint(buf, len, &pos, &v) != 0) break;
            if (field == 3) ts = (int64_t)v; else status = (int)v;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
    const char *rjid = hist_resolve_jid(jid);
    if (hist_is_ignored(rjid)) return;
    if (!from_me && push[0]) wa_upsert_pushname(rjid, push);
    if (has_text) {
        store_add_message_ex(rjid, mid, from_me, ts, from_me && !status ? WA_STATUS_SERVER_ACK : status, text);
        wa_set_group_sender(rjid, mid, part, push, from_me);
        if (has_media && (md.type == WA_MEDIA_IMAGE || md.type == WA_MEDIA_STICKER) && ts > 0 && time(NULL) - ts < 7 * 86400 && g_hist_img_dl < 32) { g_hist_img_dl++; wa_download_media_async(mid, &md); }
        else if (!has_media && strncmp(text, "[Gambar]", 8) == 0) LOG_W("media", "hist no desc id=%s", mid);
    }
}

void hist_parse_conversation(const uint8_t *buf, size_t len) {
    char jid[128] = {0}, pn[128] = {0}, name[128] = {0}; size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0, blen = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3); uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 38 || field == 25 || field == 26)) {
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? jid : (field == 38) ? pn : (!name[0] ? name : NULL);
            if (dst) {
                size_t n = (size_t)blen < 127 ? (size_t)blen : 127;
                memcpy(dst, buf + pos, n); dst[n] = '\0';
            }
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
    if (jid[0] && pn[0]) hist_lid_add(jid, pn);
    const char *rjid = pn[0] ? pn : hist_resolve_jid(jid);
    if (hist_is_ignored(rjid)) return;
    store_upsert_contact(rjid, name[0] ? name : NULL);
    pos = 0;
    while (pos < len) {
        uint64_t tag = 0, blen = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3); uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 2) {
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            const uint8_t *w = NULL; size_t wlen = 0;
            if (as_read_inner(buf + pos, (size_t)blen, 1, &w, &wlen) == 0) parse_web_msg(w, wlen, rjid);
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
}
