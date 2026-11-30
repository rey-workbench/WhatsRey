#include "pb.h"

#include <string.h>

int pb_write_u64(pb_buf_t *b, uint32_t field, uint64_t v) {
    if (pb_write_tag(b, field, 0) != 0) return -1;
    return pb_write_varint(b, v);
}

int pb_read_tag(const uint8_t *buf, size_t len, size_t *pos, uint32_t *fn, uint8_t *wt) {
    uint64_t t = 0;
    if (pb_read_varint(buf, len, pos, &t) != 0) return -1;
    *fn = (uint32_t)(t >> 3);
    *wt = (uint8_t)(t & 7);
    return 0;
}

int pb_read_sub(const uint8_t *buf, size_t len, size_t *pos, const uint8_t **sub, size_t *slen) {
    uint64_t l = 0;
    if (pb_read_varint(buf, len, pos, &l) != 0 || *pos + l > len) return -1;
    *sub = buf + *pos;
    *slen = (size_t)l;
    *pos += (size_t)l;
    return 0;
}

int pb_read_str(const uint8_t *buf, size_t len, size_t *pos, char *out, size_t cap) {
    const uint8_t *sub = NULL;
    size_t slen = 0;
    if (pb_read_sub(buf, len, pos, &sub, &slen) != 0) return -1;
    if (cap) {
        size_t c = slen < cap - 1 ? slen : cap - 1;
        memcpy(out, sub, c);
        out[c] = '\0';
    }
    return 0;
}
