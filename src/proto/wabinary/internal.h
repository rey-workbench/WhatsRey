#ifndef WAB_INTERNAL_H
#define WAB_INTERNAL_H

#include "wabinary.h"

enum {
    TAG_LIST_EMPTY = 0,
    TAG_DICT_0     = 236,
    TAG_DICT_1     = 237,
    TAG_DICT_2     = 238,
    TAG_DICT_3     = 239,
    TAG_AD_JID     = 247,
    TAG_LIST_8     = 248,
    TAG_LIST_16    = 249,
    TAG_JID_PAIR   = 250,
    TAG_HEX_8      = 251,
    TAG_BINARY_8   = 252,
    TAG_BINARY_20  = 253,
    TAG_BINARY_32  = 254,
    TAG_NIBBLE_8   = 255
};

typedef struct {
    const uint8_t *buf;
    size_t len;
    size_t pos;
} wab_reader_t;

char *wab_xstrdup(const char *s);
const char *wab_get_single_token(uint8_t idx);
const char *wab_get_double_token(uint8_t dict_tag, uint8_t idx);
int wab_find_single_token(const char *s);
int wab_find_double_token(const char *s, uint8_t *dict_out, uint8_t *idx_out);

int wab_rd_u8(wab_reader_t *r, uint8_t *out);
int wab_rd_u16(wab_reader_t *r, uint16_t *out);
int wab_rd_u20(wab_reader_t *r, uint32_t *out);
int wab_rd_u32(wab_reader_t *r, uint32_t *out);
int wab_rd_bytes(wab_reader_t *r, size_t n, uint8_t **out);
int wab_read_packed8(wab_reader_t *r, uint8_t tag, char **out);
int wab_read_string(wab_reader_t *r, uint8_t tag, char **out, size_t *out_len);

#endif
