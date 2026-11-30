#include "wabinary.h"
#include "wa_tokens.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

enum {
    TAG_LIST_EMPTY   = 0,
    TAG_DICT_0       = 236,
    TAG_DICT_1       = 237,
    TAG_DICT_2       = 238,
    TAG_DICT_3       = 239,
    TAG_AD_JID       = 247,
    TAG_LIST_8       = 248,
    TAG_LIST_16      = 249,
    TAG_JID_PAIR     = 250,
    TAG_HEX_8        = 251,
    TAG_BINARY_8     = 252,
    TAG_BINARY_20    = 253,
    TAG_BINARY_32    = 254,
    TAG_NIBBLE_8     = 255
};

static const char *SINGLE_BYTE_TOKENS[] = {
    "", "xmlstreamstart", "xmlstreamend", "s.whatsapp.net", "type", "participant",
    "from", "receipt", "id", "notification", "disappearing_mode", "status", "jid",
    "broadcast", "user", "devices", "device_hash", "to", "offline", "message",
    "result", "class", "xmlns", "duration", "notify", "iq", "t", "ack", "g.us",
    "enc", "urn:xmpp:whatsapp:push", "presence", "config_value", "picture",
    "verified_name", "config_code", "key-index-list", "contact", "mediatype",
    "routing_info", "edge_routing", "get", "read", "urn:xmpp:ping",
    "fallback_hostname", "0", "chatstate", "business_hours_config", "unavailable",
    "download_buckets", "skmsg", "verified_level", "composing", "handshake",
    "device-list", "media", "text", "fallback_ip4", "media_conn", "device",
    "creation", "location", "config", "item", "fallback_ip6", "count",
    "w:profile:picture", "image", "business", "2", "hostname", "call-creator",
    "display_name", "relaylatency", "platform", "abprops", "success", "msg",
    "offline_preview", "prop", "key-index", "v", "day_of_week", "pkmsg",
    "version", "1", "ping", "w:p", "download", "video", "set", "specific_hours",
    "props", "primary", "unknown", "hash", "commerce_experience", "last",
    "subscribe", "max_buckets", "call", "profile", "member_since_text",
    "close_time", "call-id", "sticker", "mode", "participants", "value", "query",
    "profile_options", "open_time", "code", "list", "host", "ts", "contacts",
    "upload", "lid", "preview", "update", "usync", "w:stats", "delivery",
    "auth_ttl", "context", "fail", "cart_enabled", "appdata", "category", "atn",
    "direct_connection", "decrypt-fail", "relay_id", "mmg-fallback.whatsapp.net",
    "target", "available", "name", "last_id", "mmg.whatsapp.net", "categories",
    "401", "is_new", "index", "tctoken", "ip4", "token_id", "latency",
    "recipient", "edit", "ip6", "add", "thumbnail-document", "26", "paused",
    "true", "identity", "stream:error", "key", "sidelist", "background", "audio",
    "3", "thumbnail-image", "biz-cover-photo", "cat", "gcm", "thumbnail-video",
    "error", "auth", "deny", "serial", "in", "registration", "thumbnail-link",
    "remove", "00", "gif", "thumbnail-gif", "tag", "capability", "multicast",
    "item-not-found", "description", "business_hours", "config_expo_key",
    "md-app-state", "expiration", "fallback", "ttl", "300", "md-msg-hist",
    "device_orientation", "out", "w:m", "open_24h", "side_list", "token",
    "inactive", "01", "document", "te2", "played", "encrypt", "msgr", "hide",
    "direct_path", "12", "state", "not-authorized", "url", "terminate",
    "signature", "status-revoke-delay", "02", "te", "linked_accounts",
    "trusted_contact", "timezone", "ptt", "kyc-id", "privacy_token",
    "readreceipts", "appointment_only", "address", "expected_ts", "privacy", "7",
    "android", "interactive", "device-identity", "enabled", "attribute_padding",
    "1080", "03", "screen_height"
};

static const size_t SINGLE_TOKEN_COUNT = sizeof(SINGLE_BYTE_TOKENS) / sizeof(SINGLE_BYTE_TOKENS[0]);

static char *xstrdup(const char *s) {
    size_t n = strlen(s);
    char *p = malloc(n + 1);
    if (p) memcpy(p, s, n + 1);
    return p;
}

wa_node_t *wa_node_new(const char *tag) {
    wa_node_t *n = calloc(1, sizeof(*n));
    if (!n) return NULL;
    n->tag = xstrdup(tag ? tag : "");
    if (!n->tag) { free(n); return NULL; }
    return n;
}

void wa_node_free(wa_node_t *node) {
    if (!node) return;
    free(node->tag);
    for (size_t i = 0; i < node->attr_count; ++i) {
        free(node->attr_keys[i]);
        free(node->attr_vals[i]);
    }
    free(node->attr_keys);
    free(node->attr_vals);
    for (size_t i = 0; i < node->child_count; ++i) {
        wa_node_free(node->children[i]);
    }
    free(node->children);
    free(node->content);
    free(node);
}

int wa_node_set_attr(wa_node_t *node, const char *key, const char *val) {
    char **nk = realloc(node->attr_keys, (node->attr_count + 1) * sizeof(char *));
    char **nv = realloc(node->attr_vals, (node->attr_count + 1) * sizeof(char *));
    if (!nk || !nv) {
        free(nk ? nk : node->attr_keys);
        free(nv ? nv : node->attr_vals);
        return -1;
    }
    node->attr_keys = nk;
    node->attr_vals = nv;
    node->attr_keys[node->attr_count] = xstrdup(key);
    node->attr_vals[node->attr_count] = xstrdup(val);
    if (!node->attr_keys[node->attr_count] || !node->attr_vals[node->attr_count]) return -1;
    node->attr_count++;
    return 0;
}

int wa_node_add_child(wa_node_t *node, wa_node_t *child) {
    wa_node_t **nc = realloc(node->children, (node->child_count + 1) * sizeof(wa_node_t *));
    if (!nc) return -1;
    node->children = nc;
    node->children[node->child_count++] = child;
    return 0;
}

const char *wa_node_get_attr(const wa_node_t *node, const char *key) {
    if (!node) return NULL;
    for (size_t i = 0; i < node->attr_count; ++i) {
        if (strcmp(node->attr_keys[i], key) == 0) return node->attr_vals[i];
    }
    return NULL;
}

const wa_node_t *wa_node_find_child(const wa_node_t *node, const char *tag) {
    if (!node) return NULL;
    for (size_t i = 0; i < node->child_count; ++i) {
        if (strcmp(node->children[i]->tag, tag) == 0) return node->children[i];
    }
    return NULL;
}

typedef struct {
    const uint8_t *buf;
    size_t len;
    size_t pos;
} reader_t;

static int rd_u8(reader_t *r, uint8_t *out) {
    if (r->pos >= r->len) return -1;
    *out = r->buf[r->pos++];
    return 0;
}

static int rd_u16(reader_t *r, uint16_t *out) {
    if (r->pos + 2 > r->len) return -1;
    *out = (uint16_t)(((uint16_t)r->buf[r->pos] << 8) | r->buf[r->pos + 1]);
    r->pos += 2;
    return 0;
}

static int rd_u20(reader_t *r, uint32_t *out) {
    if (r->pos + 3 > r->len) return -1;
    *out = ((uint32_t)(r->buf[r->pos] & 0x0F) << 16) |
           ((uint32_t)r->buf[r->pos + 1] << 8) | r->buf[r->pos + 2];
    r->pos += 3;
    return 0;
}

static int rd_u32(reader_t *r, uint32_t *out) {
    if (r->pos + 4 > r->len) return -1;
    *out = ((uint32_t)r->buf[r->pos] << 24) | ((uint32_t)r->buf[r->pos + 1] << 16) |
           ((uint32_t)r->buf[r->pos + 2] << 8) | r->buf[r->pos + 3];
    r->pos += 4;
    return 0;
}

static int rd_bytes(reader_t *r, size_t n, uint8_t **out) {
    if (r->pos + n > r->len) return -1;
    uint8_t *p = malloc(n + 1);
    if (!p) return -1;
    if (n > 0) memcpy(p, r->buf + r->pos, n);
    p[n] = '\0';
    r->pos += n;
    *out = p;
    return 0;
}

static char unpack_nibble(uint8_t v) {
    if (v <= 9) return (char)('0' + v);
    if (v == 10) return '-';
    if (v == 11) return '.';
    return '\0';
}

static char unpack_hex(uint8_t v) {
    if (v <= 9) return (char)('0' + v);
    if (v <= 15) return (char)('A' + (v - 10));
    return '\0';
}

static int read_packed8(reader_t *r, uint8_t tag, char **out) {
    uint8_t start = 0;
    if (rd_u8(r, &start) != 0) return -1;
    size_t len = start & 0x7F;
    char *s = malloc(len * 2 + 1);
    if (!s) return -1;
    size_t j = 0;
    for (size_t i = 0; i < len; ++i) {
        uint8_t b = 0;
        if (rd_u8(r, &b) != 0) { free(s); return -1; }
        uint8_t hi = (b >> 4) & 0x0F;
        uint8_t lo = b & 0x0F;
        char c1 = (tag == TAG_NIBBLE_8) ? unpack_nibble(hi) : unpack_hex(hi);
        char c2 = (tag == TAG_NIBBLE_8) ? unpack_nibble(lo) : unpack_hex(lo);
        if (c1) s[j++] = c1;
        if (!(i == len - 1 && (start & 0x80)) && c2) s[j++] = c2;
    }
    s[j] = '\0';
    *out = s;
    return 0;
}

static int read_string(reader_t *r, uint8_t tag, char **out, size_t *out_len) {
    if (tag >= 1 && tag < 236) {
        if (tag < SINGLE_TOKEN_COUNT) {
            *out = xstrdup(SINGLE_BYTE_TOKENS[tag]);
        } else {
            char tmp[24];
            snprintf(tmp, sizeof(tmp), "tok_%u", tag);
            *out = xstrdup(tmp);
        }
        if (out_len) *out_len = *out ? strlen(*out) : 0;
        return *out ? 0 : -1;
    }
    if (tag >= TAG_DICT_0 && tag <= TAG_DICT_3) {
        uint8_t idx = 0;
        if (rd_u8(r, &idx) != 0) return -1;
        const char *tok = DOUBLE_BYTE_TOKENS[tag - TAG_DICT_0][idx];
        *out = xstrdup(tok ? tok : "");
        if (out_len) *out_len = *out ? strlen(*out) : 0;
        return *out ? 0 : -1;
    }
    if (tag == TAG_LIST_EMPTY) {
        *out = xstrdup("");
        if (out_len) *out_len = 0;
        return *out ? 0 : -1;
    }
    if (tag == TAG_BINARY_8) {
        uint8_t n = 0;
        if (rd_u8(r, &n) != 0) return -1;
        if (out_len) *out_len = n;
        return rd_bytes(r, n, (uint8_t **)out);
    }
    if (tag == TAG_BINARY_20) {
        uint32_t n = 0;
        if (rd_u20(r, &n) != 0) return -1;
        if (out_len) *out_len = n;
        return rd_bytes(r, n, (uint8_t **)out);
    }
    if (tag == TAG_BINARY_32) {
        uint32_t n = 0;
        if (rd_u32(r, &n) != 0) return -1;
        if (out_len) *out_len = n;
        return rd_bytes(r, n, (uint8_t **)out);
    }
    if (tag == TAG_NIBBLE_8 || tag == TAG_HEX_8) {
        if (read_packed8(r, tag, out) != 0) return -1;
        if (out_len) *out_len = strlen(*out);
        return 0;
    }
    if (tag == TAG_JID_PAIR) {
        uint8_t t1 = 0, t2 = 0;
        char *u = NULL, *s = NULL;
        if (rd_u8(r, &t1) != 0 || read_string(r, t1, &u, NULL) != 0 ||
            rd_u8(r, &t2) != 0 || read_string(r, t2, &s, NULL) != 0) {
            free(u); free(s); return -1;
        }
        size_t tot = strlen(u) + 1 + strlen(s) + 1;
        *out = malloc(tot);
        if (*out) {
            if (u[0]) snprintf(*out, tot, "%s@%s", u, s);
            else snprintf(*out, tot, "%s", s);
        }
        free(u); free(s);
        if (out_len) *out_len = *out ? strlen(*out) : 0;
        return *out ? 0 : -1;
    }
    if (tag == TAG_AD_JID) {
        uint8_t domain = 0, dev = 0, tuser = 0;
        char *user = NULL;
        if (rd_u8(r, &domain) != 0 || rd_u8(r, &dev) != 0 ||
            rd_u8(r, &tuser) != 0 || read_string(r, tuser, &user, NULL) != 0) {
            free(user); return -1;
        }
        size_t tot = strlen(user) + 32;
        *out = malloc(tot);
        if (*out) snprintf(*out, tot, "%s:%u@s.whatsapp.net", user, dev);
        free(user);
        if (out_len) *out_len = *out ? strlen(*out) : 0;
        return *out ? 0 : -1;
    }
    return -1;
}

static int read_list_size(reader_t *r, uint8_t tag, size_t *out) {
    if (tag == TAG_LIST_EMPTY) { *out = 0; return 0; }
    if (tag == TAG_LIST_8) { uint8_t n = 0; if (rd_u8(r, &n) != 0) return -1; *out = n; return 0; }
    if (tag == TAG_LIST_16) { uint16_t n = 0; if (rd_u16(r, &n) != 0) return -1; *out = n; return 0; }
    return -1;
}

static int decode_node(reader_t *r, wa_node_t **out) {
    uint8_t ltag = 0;
    size_t list_sz = 0;
    if (rd_u8(r, &ltag) != 0 || read_list_size(r, ltag, &list_sz) != 0 || list_sz == 0)
        return -1;

    uint8_t desc_tag = 0;
    char *tag_str = NULL;
    if (rd_u8(r, &desc_tag) != 0 || read_string(r, desc_tag, &tag_str, NULL) != 0)
        return -1;

    wa_node_t *node = wa_node_new(tag_str);
    free(tag_str);
    if (!node) return -1;

    size_t attr_pairs = (list_sz - 1) >> 1;
    for (size_t i = 0; i < attr_pairs; ++i) {
        uint8_t kt = 0, vt = 0;
        char *k = NULL, *v = NULL;
        if (rd_u8(r, &kt) != 0 || read_string(r, kt, &k, NULL) != 0 ||
            rd_u8(r, &vt) != 0 || read_string(r, vt, &v, NULL) != 0) {
            free(k); free(v); wa_node_free(node); return -1;
        }
        wa_node_set_attr(node, k, v);
        free(k); free(v);
    }

    if ((list_sz & 1) == 0) {
        uint8_t ctag = 0;
        if (rd_u8(r, &ctag) != 0) { wa_node_free(node); return -1; }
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
            if (read_string(r, ctag, &data, &dlen) != 0) { wa_node_free(node); return -1; }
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
            if (zrc == Z_OK) {
                payload = uncomp;
                plen = (size_t)out_len;
                break;
            }
            free(uncomp);
            uncomp = NULL;
            if (zrc != Z_BUF_ERROR) return -1;
            cap *= 2;
        }
        if (!uncomp) return -1;
    }

    reader_t r = {.buf = payload, .len = plen, .pos = 0};
    int rc = decode_node(&r, out);
    free(uncomp);
    return rc;
}

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} writer_t;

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

static int find_single_token(const char *s) {
    for (size_t i = 1; i < SINGLE_TOKEN_COUNT; ++i) {
        if (strcmp(SINGLE_BYTE_TOKENS[i], s) == 0) return (int)i;
    }
    return -1;
}

static int find_double_token(const char *s, uint8_t *dict_out, uint8_t *idx_out) {
    for (int d = 0; d < 4; ++d) {
        for (int i = 0; i < 256; ++i) {
            if (DOUBLE_BYTE_TOKENS[d][i] && strcmp(DOUBLE_BYTE_TOKENS[d][i], s) == 0) {
                *dict_out = (uint8_t)(TAG_DICT_0 + d);
                *idx_out = (uint8_t)i;
                return 0;
            }
        }
    }
    return -1;
}

static int wr_binary(writer_t *w, const uint8_t *data, size_t len) {
    if (len == 0) return wr_u8(w, TAG_LIST_EMPTY);
    if (len < 256) {
        if (wr_u8(w, TAG_BINARY_8) != 0 || wr_u8(w, (uint8_t)len) != 0) return -1;
        return wr_bytes(w, data, len);
    }
    if (len < (1U << 20)) {
        uint8_t hdr[4] = {TAG_BINARY_20, (uint8_t)((len >> 16) & 0x0F),
                          (uint8_t)((len >> 8) & 0xFF), (uint8_t)(len & 0xFF)};
        if (wr_bytes(w, hdr, 4) != 0) return -1;
        return wr_bytes(w, data, len);
    }
    return -1;
}

static int wr_string(writer_t *w, const char *s, size_t len) {
    if (len == 0) return wr_u8(w, TAG_LIST_EMPTY);
    if (strlen(s) == len) {
        int tok = find_single_token(s);
        if (tok > 0) return wr_u8(w, (uint8_t)tok);
        uint8_t dict = 0, idx = 0;
        if (find_double_token(s, &dict, &idx) == 0) {
            uint8_t pair[2] = {dict, idx};
            return wr_bytes(w, pair, 2);
        }
        const char *at = strchr(s, '@');
        if (at && at > s) {
            const char *colon = strchr(s, ':');
            if (colon && colon < at) {
                uint8_t dev = (uint8_t)strtoul(colon + 1, NULL, 10);
                uint8_t domain = (strncmp(at + 1, "lid", 3) == 0) ? 1 : 0;
                if (wr_u8(w, TAG_AD_JID) != 0 || wr_u8(w, domain) != 0 || wr_u8(w, dev) != 0)
                    return -1;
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
    if (n < 256) {
        uint8_t hdr[2] = {TAG_LIST_8, (uint8_t)n};
        return wr_bytes(w, hdr, 2);
    }
    uint8_t hdr[3] = {TAG_LIST_16, (uint8_t)((n >> 8) & 0xFF), (uint8_t)(n & 0xFF)};
    return wr_bytes(w, hdr, 3);
}

static int encode_node(writer_t *w, const wa_node_t *node) {
    int has_content = (node->child_count > 0 || node->content_len > 0);
    size_t list_sz = 1 + node->attr_count * 2 + (has_content ? 1 : 0);
    if (wr_list_header(w, list_sz) != 0) return -1;
    if (wr_string(w, node->tag, strlen(node->tag)) != 0) return -1;
    for (size_t i = 0; i < node->attr_count; ++i) {
        if (wr_string(w, node->attr_keys[i], strlen(node->attr_keys[i])) != 0) return -1;
        if (wr_string(w, node->attr_vals[i], strlen(node->attr_vals[i])) != 0) return -1;
    }
    if (node->child_count > 0) {
        if (wr_list_header(w, node->child_count) != 0) return -1;
        for (size_t i = 0; i < node->child_count; ++i) {
            if (encode_node(w, node->children[i]) != 0) return -1;
        }
    } else if (node->content_len > 0) {
        if (wr_binary(w, node->content, node->content_len) != 0) return -1;
    }
    return 0;
}

int wa_node_encode(const wa_node_t *node, uint8_t **out, size_t *len) {
    writer_t w = {0};
    if (wr_u8(&w, 0x00) != 0 || encode_node(&w, node) != 0) {
        free(w.data);
        return -1;
    }
    *out = w.data;
    *len = w.len;
    return 0;
}

void wa_node_dump(const wa_node_t *node, int indent) {
    if (!node) return;
    for (int i = 0; i < indent; ++i) putchar(' ');
    printf("<%s", node->tag);
    for (size_t i = 0; i < node->attr_count; ++i) {
        printf(" %s=\"%s\"", node->attr_keys[i], node->attr_vals[i]);
    }
    if (node->child_count == 0 && node->content_len == 0) {
        printf("/>\n");
        return;
    }
    printf(">");
    if (node->child_count > 0) {
        putchar('\n');
        for (size_t i = 0; i < node->child_count; ++i) {
            wa_node_dump(node->children[i], indent + 2);
        }
        for (int i = 0; i < indent; ++i) putchar(' ');
    } else if (node->content_len > 0) {
        printf("[%zu bytes]", node->content_len);
    }
    printf("</%s>\n", node->tag);
}
