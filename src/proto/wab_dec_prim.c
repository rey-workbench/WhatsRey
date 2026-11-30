#include "wab_internal.h"

#include <stdlib.h>
#include <string.h>

int wab_rd_u8(wab_reader_t *r, uint8_t *out) {
    if (r->pos >= r->len) return -1;
    *out = r->buf[r->pos++];
    return 0;
}

int wab_rd_u16(wab_reader_t *r, uint16_t *out) {
    if (r->pos + 2 > r->len) return -1;
    *out = (uint16_t)(((uint16_t)r->buf[r->pos] << 8) | r->buf[r->pos + 1]);
    r->pos += 2;
    return 0;
}

int wab_rd_u20(wab_reader_t *r, uint32_t *out) {
    if (r->pos + 3 > r->len) return -1;
    *out = ((uint32_t)(r->buf[r->pos] & 0x0F) << 16) |
           ((uint32_t)r->buf[r->pos + 1] << 8) | r->buf[r->pos + 2];
    r->pos += 3;
    return 0;
}

int wab_rd_u32(wab_reader_t *r, uint32_t *out) {
    if (r->pos + 4 > r->len) return -1;
    *out = ((uint32_t)r->buf[r->pos] << 24) | ((uint32_t)r->buf[r->pos + 1] << 16) |
           ((uint32_t)r->buf[r->pos + 2] << 8) | r->buf[r->pos + 3];
    r->pos += 4;
    return 0;
}

int wab_rd_bytes(wab_reader_t *r, size_t n, uint8_t **out) {
    if (r->pos + n > r->len) return -1;
    uint8_t *p = malloc(n + 1);
    if (!p) return -1;
    if (n > 0) memcpy(p, r->buf + r->pos, n);
    p[n] = '\0';
    r->pos += n;
    *out = p;
    return 0;
}

static char unpack_ch(uint8_t tag, uint8_t v) {
    if (v <= 9) return (char)('0' + v);
    if (tag == TAG_NIBBLE_8) return v == 10 ? '-' : (v == 11 ? '.' : '\0');
    return v <= 15 ? (char)('A' + (v - 10)) : '\0';
}

int wab_read_packed8(wab_reader_t *r, uint8_t tag, char **out) {
    uint8_t start = 0;
    if (wab_rd_u8(r, &start) != 0) return -1;
    size_t len = start & 0x7F, j = 0;
    char *s = malloc(len * 2 + 1);
    if (!s) return -1;
    for (size_t i = 0; i < len; ++i) {
        uint8_t b = 0;
        if (wab_rd_u8(r, &b) != 0) { free(s); return -1; }
        char c1 = unpack_ch(tag, (b >> 4) & 0x0F), c2 = unpack_ch(tag, b & 0x0F);
        if (c1) s[j++] = c1;
        if (!(i == len - 1 && (start & 0x80)) && c2) s[j++] = c2;
    }
    s[j] = '\0';
    *out = s;
    return 0;
}
