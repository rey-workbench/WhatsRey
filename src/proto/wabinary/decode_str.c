#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int wab_read_string(wab_reader_t *r, uint8_t tag, char **out, size_t *out_len) {
    if (tag >= 1 && tag < 236) {
        const char *tok = wab_get_single_token(tag);
        char tmp[24];
        if (!tok) { snprintf(tmp, sizeof(tmp), "tok_%u", tag); tok = tmp; }
        *out = wab_xstrdup(tok);
        if (out_len) *out_len = *out ? strlen(*out) : 0;
        return *out ? 0 : -1;
    }
    if (tag >= TAG_DICT_0 && tag <= TAG_DICT_3) {
        uint8_t idx = 0;
        if (wab_rd_u8(r, &idx) != 0) return -1;
        const char *tok = wab_get_double_token(tag, idx);
        *out = wab_xstrdup(tok ? tok : "");
        if (out_len) *out_len = *out ? strlen(*out) : 0;
        return *out ? 0 : -1;
    }
    if (tag == TAG_LIST_EMPTY) {
        *out = wab_xstrdup("");
        if (out_len) *out_len = 0;
        return *out ? 0 : -1;
    }
    if (tag == TAG_BINARY_8 || tag == TAG_BINARY_20 || tag == TAG_BINARY_32) {
        uint32_t n = 0; uint8_t n8 = 0;
        if (tag == TAG_BINARY_8) { if (wab_rd_u8(r, &n8) != 0) return -1; n = n8; }
        else if (tag == TAG_BINARY_20) { if (wab_rd_u20(r, &n) != 0) return -1; }
        else { if (wab_rd_u32(r, &n) != 0) return -1; }
        if (out_len) *out_len = n;
        return wab_rd_bytes(r, n, (uint8_t **)out);
    }
    if (tag == TAG_NIBBLE_8 || tag == TAG_HEX_8) {
        if (wab_read_packed8(r, tag, out) != 0) return -1;
        if (out_len) *out_len = strlen(*out);
        return 0;
    }
    if (tag == TAG_JID_PAIR || tag == TAG_AD_JID) {
        uint8_t t1 = 0, t2 = 0, dom = 0, dev = 0;
        char *u = NULL, *s = NULL;
        if (tag == TAG_JID_PAIR) {
            if (wab_rd_u8(r, &t1) != 0 || wab_read_string(r, t1, &u, NULL) != 0 ||
                wab_rd_u8(r, &t2) != 0 || wab_read_string(r, t2, &s, NULL) != 0) { free(u); free(s); return -1; }
            size_t tot = strlen(u) + strlen(s) + 2;
            *out = malloc(tot);
            if (*out) { if (u[0]) snprintf(*out, tot, "%s@%s", u, s); else snprintf(*out, tot, "%s", s); }
            free(u); free(s);
        } else {
            if (wab_rd_u8(r, &dom) != 0 || wab_rd_u8(r, &dev) != 0 ||
                wab_rd_u8(r, &t1) != 0 || wab_read_string(r, t1, &u, NULL) != 0) { free(u); return -1; }
            const char *srv = (dom == 1) ? "lid" : (dom == 2) ? "hosted" : (dom == 129) ? "hosted.lid" : "s.whatsapp.net";
            size_t tot = strlen(u) + 32;
            *out = malloc(tot);
            if (*out) {
                if (dev) snprintf(*out, tot, "%s:%u@%s", u, dev, srv);
                else snprintf(*out, tot, "%s@%s", u, srv);
            }
            free(u);
        }
        if (out_len) *out_len = *out ? strlen(*out) : 0;
        return *out ? 0 : -1;
    }
    if (tag == 245 || tag == 247) {
        uint8_t t1 = 0, t2 = 0; uint16_t d16 = 0; char *u = NULL, *s = NULL;
        if (wab_rd_u8(r, &t1) != 0 || wab_read_string(r, t1, &u, NULL) != 0 ||
            wab_rd_u16(r, &d16) != 0 || wab_rd_u8(r, &t2) != 0 || wab_read_string(r, t2, &s, NULL) != 0) {
            free(u); free(s); return -1;
        }
        size_t tot = strlen(u) + strlen(s) + 16;
        *out = malloc(tot);
        if (*out) snprintf(*out, tot, "%s:%u@%s", u, d16, s);
        free(u); free(s);
        if (out_len) *out_len = *out ? strlen(*out) : 0;
        return *out ? 0 : -1;
    }
    return -1;
}
