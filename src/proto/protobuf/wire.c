#include "pb.h"

#include <stdlib.h>
#include <string.h>

void pb_buf_init(pb_buf_t *b) { b->data = NULL; b->len = b->cap = 0; }

void pb_buf_free(pb_buf_t *b) {
    free(b->data);
    b->data = NULL;
    b->len = b->cap = 0;
}

int pb_buf_append(pb_buf_t *b, const uint8_t *src, size_t len) {
    if (len == 0) return 0;
    if (b->len + len > b->cap) {
        size_t ncap = b->cap ? b->cap * 2 : 128;
        while (ncap < b->len + len) ncap *= 2;
        uint8_t *tmp = realloc(b->data, ncap);
        if (!tmp) return -1;
        b->data = tmp;
        b->cap = ncap;
    }
    memcpy(b->data + b->len, src, len);
    b->len += len;
    return 0;
}

int pb_write_varint(pb_buf_t *b, uint64_t v) {
    uint8_t tmp[10];
    size_t n = 0;
    do {
        uint8_t byte = (uint8_t)(v & 0x7F);
        v >>= 7;
        if (v) byte |= 0x80;
        tmp[n++] = byte;
    } while (v);
    return pb_buf_append(b, tmp, n);
}

int pb_write_tag(pb_buf_t *b, uint32_t field, uint8_t wire_type) {
    return pb_write_varint(b, ((uint64_t)field << 3) | (wire_type & 7));
}

int pb_write_u32(pb_buf_t *b, uint32_t field, uint32_t v) {
    if (pb_write_tag(b, field, 0) != 0) return -1;
    return pb_write_varint(b, v);
}

int pb_write_bool(pb_buf_t *b, uint32_t field, int v) {
    return pb_write_u32(b, field, v ? 1 : 0);
}

int pb_write_bytes(pb_buf_t *b, uint32_t field, const uint8_t *data, size_t len) {
    if (pb_write_tag(b, field, 2) != 0) return -1;
    if (pb_write_varint(b, len) != 0) return -1;
    return pb_buf_append(b, data, len);
}

int pb_write_string(pb_buf_t *b, uint32_t field, const char *s) {
    return pb_write_bytes(b, field, (const uint8_t *)s, strlen(s));
}

int pb_read_varint(const uint8_t *buf, size_t len, size_t *pos, uint64_t *out) {
    uint64_t res = 0;
    int shift = 0;
    while (*pos < len && shift <= 63) {
        uint8_t byte = buf[(*pos)++];
        res |= (uint64_t)(byte & 0x7F) << shift;
        if (!(byte & 0x80)) { *out = res; return 0; }
        shift += 7;
    }
    return -1;
}

int pb_skip_field(const uint8_t *buf, size_t len, size_t *pos, uint8_t wire) {
    uint64_t v = 0;
    switch (wire) {
        case 0: return pb_read_varint(buf, len, pos, &v);
        case 1: if (*pos + 8 > len) return -1; *pos += 8; return 0;
        case 2:
            if (pb_read_varint(buf, len, pos, &v) != 0 || *pos + v > len) return -1;
            *pos += (size_t)v;
            return 0;
        case 5: if (*pos + 4 > len) return -1; *pos += 4; return 0;
        default: return -1;
    }
}

void pb_write_be32(uint8_t out[4], uint32_t v) {
    out[0] = (uint8_t)((v >> 24) & 0xFF); out[1] = (uint8_t)((v >> 16) & 0xFF);
    out[2] = (uint8_t)((v >> 8) & 0xFF);  out[3] = (uint8_t)(v & 0xFF);
}

void pb_write_be24(uint8_t out[3], uint32_t v) {
    out[0] = (uint8_t)((v >> 16) & 0xFF);
    out[1] = (uint8_t)((v >> 8) & 0xFF);
    out[2] = (uint8_t)(v & 0xFF);
}
