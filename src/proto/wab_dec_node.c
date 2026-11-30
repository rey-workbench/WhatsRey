#include "wab_internal.h"

#include <stdlib.h>
#include <zlib.h>

static int read_list_size(wab_reader_t *r, uint8_t tag, size_t *out) {
    if (tag == TAG_LIST_EMPTY) { *out = 0; return 0; }
    if (tag == TAG_LIST_8) { uint8_t n = 0; if (wab_rd_u8(r, &n) != 0) return -1; *out = n; return 0; }
    if (tag == TAG_LIST_16) { uint16_t n = 0; if (wab_rd_u16(r, &n) != 0) return -1; *out = n; return 0; }
    return -1;
}

static int decode_node(wab_reader_t *r, wa_node_t **out) {
    uint8_t ltag = 0, desc_tag = 0;
    size_t list_sz = 0;
    char *tag_str = NULL;
    if (wab_rd_u8(r, &ltag) != 0 || read_list_size(r, ltag, &list_sz) != 0 || list_sz == 0)
        return -1;
    if (wab_rd_u8(r, &desc_tag) != 0 || wab_read_string(r, desc_tag, &tag_str, NULL) != 0)
        return -1;

    wa_node_t *node = wa_node_new(tag_str);
    free(tag_str);
    if (!node) return -1;

    size_t attr_pairs = (list_sz - 1) >> 1;
    for (size_t i = 0; i < attr_pairs; ++i) {
        uint8_t kt = 0, vt = 0;
        char *k = NULL, *v = NULL;
        if (wab_rd_u8(r, &kt) != 0 || wab_read_string(r, kt, &k, NULL) != 0 ||
            wab_rd_u8(r, &vt) != 0 || wab_read_string(r, vt, &v, NULL) != 0) {
            free(k); free(v); wa_node_free(node); return -1;
        }
        wa_node_set_attr(node, k, v);
        free(k); free(v);
    }

    if ((list_sz & 1) == 0) {
        uint8_t ctag = 0;
        if (wab_rd_u8(r, &ctag) != 0) { wa_node_free(node); return -1; }
        if (ctag == TAG_LIST_EMPTY || ctag == TAG_LIST_8 || ctag == TAG_LIST_16) {
            size_t cnt = 0;
            if (read_list_size(r, ctag, &cnt) != 0) { wa_node_free(node); return -1; }
            for (size_t i = 0; i < cnt; ++i) {
                wa_node_t *child = NULL;
                if (decode_node(r, &child) != 0) { wa_node_free(node); return -1; }
                wa_node_add_child(node, child);
            }
        } else {
            char *data = NULL;
            size_t dlen = 0;
            if (wab_read_string(r, ctag, &data, &dlen) != 0) { wa_node_free(node); return -1; }
            node->content = (uint8_t *)data;
            node->content_len = dlen;
        }
    }
    *out = node;
    return 0;
}

int wa_node_decode(const uint8_t *frame, size_t len, wa_node_t **out) {
    if (len < 2) return -1;
    uint8_t flags = frame[0];
    const uint8_t *payload = frame + 1;
    size_t plen = len - 1;
    uint8_t *uncomp = NULL;

    if (flags & 0x02) {
        uLongf cap = (uLongf)(plen * 8 + 4096);
        for (int attempt = 0; attempt < 4; ++attempt) {
            uncomp = malloc(cap);
            if (!uncomp) return -1;
            uLongf out_len = cap;
            int zrc = uncompress(uncomp, &out_len, payload, (uLong)plen);
            if (zrc == Z_OK) { payload = uncomp; plen = (size_t)out_len; break; }
            free(uncomp);
            uncomp = NULL;
            if (zrc != Z_BUF_ERROR) return -1;
            cap *= 2;
        }
        if (!uncomp) return -1;
    }
    wab_reader_t r = {.buf = payload, .len = plen, .pos = 0};
    int rc = decode_node(&r, out);
    free(uncomp);
    return rc;
}
