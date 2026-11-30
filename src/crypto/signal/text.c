#include "signal.h"
#include "proto/protobuf/pb.h"

#include <string.h>

int signal_encode_text_msg(const char *text, uint8_t **out, size_t *out_len) {
    pb_buf_t b; pb_buf_init(&b);
    uint8_t pad = 0x01;
    if (pb_write_string(&b, 1, text) != 0 || pb_buf_append(&b, &pad, 1) != 0) { pb_buf_free(&b); return -1; }
    *out = b.data; *out_len = b.len;
    return 0;
}

static int decode_msg_pb(const uint8_t *buf, size_t len, char *out, size_t cap) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 0) {
            uint64_t v = 0;
            if (pb_read_varint(buf, len, &pos, &v) != 0) return -1;
        } else if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos;
            pos += (size_t)blen;
            if (field == 1) {
                size_t n = (size_t)blen < cap - 1 ? (size_t)blen : cap - 1;
                memcpy(out, p, n);
                out[n] = '\0';
                return 0;
            } else if (field == 3 || field == 7 || field == 8 || field == 9) {
                const char *tag = (field == 3) ? "[Gambar]" : (field == 7) ? "[Dokumen]"
                                : (field == 8) ? "[Audio]" : "[Video]";
                size_t n = strlen(tag) < cap - 1 ? strlen(tag) : cap - 1;
                memcpy(out, tag, n); out[n] = '\0';
                return 0;
            } else if (field == 6) {
                if (decode_msg_pb(p, (size_t)blen, out, cap) == 0) return 0;
            } else if (field == 31) {
                size_t ipos = 0;
                while (ipos < (size_t)blen) {
                    uint64_t itag = 0;
                    if (pb_read_varint(p, (size_t)blen, &ipos, &itag) != 0) break;
                    uint32_t ifield = (uint32_t)(itag >> 3);
                    uint8_t iwire = (uint8_t)(itag & 7);
                    if (iwire == 2) {
                        uint64_t ilen = 0;
                        if (pb_read_varint(p, (size_t)blen, &ipos, &ilen) != 0 || ipos + ilen > (size_t)blen) break;
                        if (ifield == 2 && decode_msg_pb(p + ipos, (size_t)ilen, out, cap) == 0) return 0;
                        ipos += (size_t)ilen;
                    } else if (pb_skip_field(p, (size_t)blen, &ipos, iwire) != 0) break;
                }
            }
        } else return -1;
    }
    return -1;
}

int signal_decode_msg_pb_raw(const uint8_t *buf, size_t len, char *out, size_t cap) {
    return decode_msg_pb(buf, len, out, cap);
}

int signal_decode_text_msg(const uint8_t *buf, size_t len, char *out, size_t cap) {
    if (len == 0 || cap == 0) return -1;
    uint8_t pad = buf[len - 1];
    size_t unpadded = (pad >= 1 && pad <= 16 && pad <= len) ? (len - pad) : len;
    return decode_msg_pb(buf, unpadded, out, cap);
}

int signal_extract_device_sent_jid(const uint8_t *buf, size_t len, char *jid_out, size_t cap) {
    if (!buf || len == 0 || !jid_out || cap == 0) return -1;
    uint8_t pad = buf[len - 1];
    size_t unpadded = (pad >= 1 && pad <= 16 && pad <= len) ? (len - pad) : len, pos = 0;
    while (pos < unpadded) {
        uint64_t tag = 0, blen = 0;
        if (pb_read_varint(buf, unpadded, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3); uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 31) {
            if (pb_read_varint(buf, unpadded, &pos, &blen) != 0 || pos + blen > unpadded) return -1;
            const uint8_t *p = buf + pos; size_t ipos = 0;
            while (ipos < (size_t)blen) {
                uint64_t itag = 0, ilen = 0;
                if (pb_read_varint(p, (size_t)blen, &ipos, &itag) != 0) return -1;
                if ((itag & 7) == 2 && (itag >> 3) == 1) {
                    if (pb_read_varint(p, (size_t)blen, &ipos, &ilen) != 0 || ipos + ilen > (size_t)blen) return -1;
                    size_t n = (size_t)ilen < cap - 1 ? (size_t)ilen : cap - 1;
                    memcpy(jid_out, p + ipos, n); jid_out[n] = '\0';
                    return n > 0 ? 0 : -1;
                }
                if (pb_skip_field(p, (size_t)blen, &ipos, (uint8_t)(itag & 7)) != 0) return -1;
            }
            return -1;
        }
        if (pb_skip_field(buf, unpadded, &pos, wire) != 0) return -1;
    }
    return -1;
}
