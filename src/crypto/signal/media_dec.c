#include "signal.h"
#include "proto/protobuf/pb.h"
#include <string.h>

static void cp_str(const uint8_t *p, size_t blen, char *dst, size_t cap) {
    size_t n = blen < cap - 1 ? blen : cap - 1;
    memcpy(dst, p, n); dst[n] = '\0';
}

static void cp_url_path(const uint8_t *p, size_t blen, char *dst, size_t cap) {
    if (dst[0]) return;
    char tmp[512]; cp_str(p, blen, tmp, sizeof(tmp));
    const char *s = strstr(tmp, "://"); s = s ? strchr(s + 3, '/') : tmp;
    if (s && s[0] == '/') cp_str((const uint8_t *)s, strlen(s), dst, cap);
}

static int parse_media_inner(const uint8_t *buf, size_t len, uint32_t kind, wa_media_desc_t *out) {
    out->type = (kind == 3) ? WA_MEDIA_IMAGE : (kind == 7) ? WA_MEDIA_DOCUMENT
              : (kind == 8) ? WA_MEDIA_AUDIO : (kind == 26) ? WA_MEDIA_STICKER : WA_MEDIA_VIDEO;
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0, blen = 0, v = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t f = (uint32_t)(tag >> 3); uint8_t w = (uint8_t)(tag & 7);
        if (w == 0) {
            if (pb_read_varint(buf, len, &pos, &v) != 0) return -1;
            if (kind == 8 && f == 6 && v) out->type = WA_MEDIA_PTT;
            if (kind == 9 && f == 8 && v) out->type = WA_MEDIA_GIF;
        } else if (w == 2) {
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos; pos += (size_t)blen;
            if (kind == 3) {
                if (f == 1) cp_url_path(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
                else if (f == 3) cp_str(p, (size_t)blen, out->caption, sizeof(out->caption));
                else if (f == 8 && blen == 32) { memcpy(out->media_key, p, 32); out->has_key = 1; }
                else if (f == 11) cp_str(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
            } else if (kind == 7) {
                if (f == 1) cp_url_path(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
                else if (f == 7 && blen == 32) { memcpy(out->media_key, p, 32); out->has_key = 1; }
                else if (f == 8) cp_str(p, (size_t)blen, out->filename, sizeof(out->filename));
                else if (f == 10) cp_str(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
            } else if (kind == 8) {
                if (f == 1) cp_url_path(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
                else if (f == 7 && blen == 32) { memcpy(out->media_key, p, 32); out->has_key = 1; }
                else if (f == 9) cp_str(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
            } else if (kind == 9) {
                if (f == 1) cp_url_path(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
                else if (f == 6 && blen == 32) { memcpy(out->media_key, p, 32); out->has_key = 1; }
                else if (f == 7) cp_str(p, (size_t)blen, out->caption, sizeof(out->caption));
                else if (f == 13) cp_str(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
            } else if (kind == 26) {
                if (f == 1) cp_url_path(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
                else if (f == 4 && blen == 32) { memcpy(out->media_key, p, 32); out->has_key = 1; }
                else if (f == 8) cp_str(p, (size_t)blen, out->direct_path, sizeof(out->direct_path));
            }
        } else if (pb_skip_field(buf, len, &pos, w) != 0) return -1;
    }
    return (out->has_key && out->direct_path[0]) ? 0 : -1;
}
static int scan_media_pb(const uint8_t *buf, size_t len, wa_media_desc_t *out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0, blen = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t f = (uint32_t)(tag >> 3); uint8_t w = (uint8_t)(tag & 7);
        if (w == 2) {
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos; pos += (size_t)blen;
            if ((f == 3 || f == 7 || f == 8 || f == 9 || f == 26) && parse_media_inner(p, (size_t)blen, f, out) == 0) return 0;
            if (f == 6 && scan_media_pb(p, (size_t)blen, out) == 0) return 0;
            if (f == 31) {
                size_t ip = 0;
                while (ip < (size_t)blen) {
                    uint64_t it = 0, il = 0;
                    if (pb_read_varint(p, (size_t)blen, &ip, &it) != 0) break;
                    if ((it & 7) == 2) {
                        if (pb_read_varint(p, (size_t)blen, &ip, &il) != 0 || ip + il > (size_t)blen) break;
                        if ((it >> 3) == 2 && scan_media_pb(p + ip, (size_t)il, out) == 0) return 0;
                        ip += (size_t)il;
                    } else if (pb_skip_field(p, (size_t)blen, &ip, (uint8_t)(it & 7)) != 0) break;
                }
            }
        } else if (pb_skip_field(buf, len, &pos, w) != 0) return -1;
    }
    return -1;
}

int signal_extract_media_msg_raw(const uint8_t *buf, size_t len, wa_media_desc_t *out) {
    if (!buf || len == 0 || !out) return -1;
    memset(out, 0, sizeof(*out));
    return scan_media_pb(buf, len, out);
}

int signal_extract_media_msg(const uint8_t *buf, size_t len, wa_media_desc_t *out) {
    if (!buf || len == 0 || !out) return -1;
    memset(out, 0, sizeof(*out));
    uint8_t pad = buf[len - 1];
    size_t unpadded = (pad >= 1 && pad <= 16 && pad <= len) ? (len - pad) : len;
    return scan_media_pb(buf, unpadded, out);
}
