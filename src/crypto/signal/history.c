#include "signal.h"
#include "proto/protobuf/pb.h"

#include <stdlib.h>
#include <string.h>

static int parse_hist_notif_pb(const uint8_t *buf, size_t len, wa_history_notif_t *out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos;
            pos += (size_t)blen;
            if (field == 5) {
                size_t n = (size_t)blen < sizeof(out->direct_path) - 1 ? (size_t)blen : sizeof(out->direct_path) - 1;
                memcpy(out->direct_path, p, n);
                out->direct_path[n] = '\0';
            } else if (field == 3 && blen == 32) {
                memcpy(out->media_key, p, 32);
                out->has_key = 1;
            } else if (field == 11 && blen > 0 && !out->inline_payload) {
                out->inline_payload = malloc((size_t)blen);
                if (out->inline_payload) { memcpy(out->inline_payload, p, (size_t)blen); out->inline_len = (size_t)blen; }
            }
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
    }
    if ((out->inline_payload && out->inline_len > 0) || (out->direct_path[0] && out->has_key)) return 0;
    free(out->inline_payload);
    out->inline_payload = NULL;
    out->inline_len = 0;
    return -1;
}

static int find_hist_in_proto_msg(const uint8_t *buf, size_t len, wa_history_notif_t *out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos;
            pos += (size_t)blen;
            if (field == 6 && parse_hist_notif_pb(p, (size_t)blen, out) == 0) return 0;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
    }
    return -1;
}

static int extract_hist_from_msg(const uint8_t *buf, size_t len, wa_history_notif_t *out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos;
            pos += (size_t)blen;
            if (field == 12 && find_hist_in_proto_msg(p, (size_t)blen, out) == 0) return 0;
            if (field == 31) {
                size_t ipos = 0;
                while (ipos < (size_t)blen) {
                    uint64_t itag = 0;
                    if (pb_read_varint(p, (size_t)blen, &ipos, &itag) != 0) break;
                    uint32_t ifield = (uint32_t)(itag >> 3);
                    uint8_t iwire = (uint8_t)(itag & 7);
                    if (iwire == 2) {
                        uint64_t ilen = 0;
                        if (pb_read_varint(p, (size_t)blen, &ipos, &ilen) != 0 || ipos + ilen > (size_t)blen) break;
                        if (ifield == 2 && extract_hist_from_msg(p + ipos, (size_t)ilen, out) == 0) return 0;
                        ipos += (size_t)ilen;
                    } else if (pb_skip_field(p, (size_t)blen, &ipos, iwire) != 0) break;
                }
            }
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
    }
    return -1;
}

int signal_extract_history_notif(const uint8_t *buf, size_t len, wa_history_notif_t *out) {
    if (!out || len == 0) return -1;
    memset(out, 0, sizeof(*out));
    uint8_t pad = buf[len - 1];
    size_t unpadded = (pad >= 1 && pad <= 16 && pad <= len) ? (len - pad) : len;
    return extract_hist_from_msg(buf, unpadded, out);
}
