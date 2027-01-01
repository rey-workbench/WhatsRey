#include "internal.h"

#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *data; size_t len; size_t cap; } writer_t;

static int wr_bytes(writer_t *w, const uint8_t *src, size_t n) {
    if (w->len + n > w->cap) {
        size_t ncap = w->cap ? w->cap * 2 : 128;
        while (ncap < w->len + n) ncap *= 2;
        uint8_t *tmp = realloc(w->data, ncap);
        if (!tmp) return -1;
        w->data = tmp;
        w->cap = ncap;
    }
    if (n > 0) memcpy(w->data + w->len, src, n);
    w->len += n;
    return 0;
}

static int wr_u8(writer_t *w, uint8_t v) { return wr_bytes(w, &v, 1); }

static int wr_binary(writer_t *w, const uint8_t *data, size_t len) {
    if (len == 0) return wr_u8(w, TAG_LIST_EMPTY);
    if (len < 256) {
        if (wr_u8(w, TAG_BINARY_8) != 0 || wr_u8(w, (uint8_t)len) != 0) return -1;
        return wr_bytes(w, data, len);
    }
    if (len < (1U << 20)) {
        uint8_t hdr[4] = {TAG_BINARY_20, (uint8_t)((len >> 16) & 0x0F),
                          (uint8_t)((len >> 8) & 0xFF), (uint8_t)(len & 0xFF)};
        return (wr_bytes(w, hdr, 4) == 0) ? wr_bytes(w, data, len) : -1;
    }
    return -1;
}

static int wr_string(writer_t *w, const char *s, size_t len) {
    if (len == 0) return wr_u8(w, TAG_LIST_EMPTY);
    if (strlen(s) == len) {
        int tok = wab_find_single_token(s);
        if (tok > 0) return wr_u8(w, (uint8_t)tok);
        uint8_t dict = 0, idx = 0;
        if (wab_find_double_token(s, &dict, &idx) == 0) {
            uint8_t pair[2] = {dict, idx};
            return wr_bytes(w, pair, 2);
        }
        const char *at = strchr(s, '@');
        if (at && at > s) {
            const char *colon = strchr(s, ':');
            if (colon && colon < at) {
                uint8_t dev = (uint8_t)strtoul(colon + 1, NULL, 10);
                uint8_t dom = (strncmp(at + 1, "lid", 3) == 0) ? 1 : 0;
                uint8_t hdr[3] = {TAG_AD_JID, dom, dev};
                if (wr_bytes(w, hdr, 3) != 0) return -1;
                return wr_string(w, s, (size_t)(colon - s));
            }
            if (wr_u8(w, TAG_JID_PAIR) != 0) return -1;
            if (wr_string(w, s, (size_t)(at - s)) != 0) return -1;
            return wr_string(w, at + 1, strlen(at + 1));
        }
    }
    return wr_binary(w, (const uint8_t *)s, len);
}

static int wr_list_header(writer_t *w, size_t n) {
    if (n == 0) return wr_u8(w, TAG_LIST_EMPTY);
    if (n < 256) { uint8_t hdr[2] = {TAG_LIST_8, (uint8_t)n}; return wr_bytes(w, hdr, 2); }
    uint8_t hdr[3] = {TAG_LIST_16, (uint8_t)((n >> 8) & 0xFF), (uint8_t)(n & 0xFF)};
    return wr_bytes(w, hdr, 3);
}

static int encode_node(writer_t *w, const wa_node_t *node) {
    int has_content = (node->child_count > 0 || node->content_len > 0);
    size_t list_sz = 1 + node->attr_count * 2 + (has_content ? 1 : 0);
    if (wr_list_header(w, list_sz) != 0 || wr_string(w, node->tag, strlen(node->tag)) != 0) return -1;
    for (size_t i = 0; i < node->attr_count; ++i) {
        const char *k = node->attr_keys[i], *v = node->attr_vals[i];
        if (wr_string(w, k, strlen(k)) != 0) return -1;
        if (strcmp(v, "s.whatsapp.net") == 0 && (!strcmp(k, "to") || !strcmp(k, "from") || !strcmp(k, "jid")) &&
            (wr_u8(w, TAG_JID_PAIR) != 0 || wr_u8(w, TAG_LIST_EMPTY) != 0)) return -1;
        if (wr_string(w, v, strlen(v)) != 0) return -1;
    }
    if (node->child_count > 0) {
        if (wr_list_header(w, node->child_count) != 0) return -1;
        for (size_t i = 0; i < node->child_count; ++i)
            if (encode_node(w, node->children[i]) != 0) return -1;
    } else if (node->content_len > 0) {
        if (wr_binary(w, node->content, node->content_len) != 0) return -1;
    }
    return 0;
}

int wa_node_encode(const wa_node_t *node, uint8_t **out, size_t *len) {
    writer_t w = {0};
    if (wr_u8(&w, 0x00) != 0 || encode_node(&w, node) != 0) { free(w.data); return -1; }
    *out = w.data;
    *len = w.len;
    return 0;
}
