#include "wa/internal.h"

#include "proto/protobuf/pb.h"
#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void parse_contact_action(const uint8_t *buf, size_t len, const char *idx_jid, size_t *updated) {
    char full[128] = {0}, first[128] = {0}, lid[128] = {0}, pn[128] = {0};
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0, blen = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3); uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 2 || field == 3 || field == 5)) {
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? full : (field == 2) ? first : (field == 3) ? lid : pn;
            size_t n = (size_t)blen < 127 ? (size_t)blen : 127;
            memcpy(dst, buf + pos, n); dst[n] = '\0'; pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
    const char *name = full[0] ? full : first;
    if (!name[0]) return;
    if (lid[0] && !strchr(lid, '@')) strncat(lid, "@lid", sizeof(lid) - strlen(lid) - 1);
    if (pn[0] && !strchr(pn, '@')) strncat(pn, "@s.whatsapp.net", sizeof(pn) - strlen(pn) - 1);
    const char *target_pn = pn[0] ? pn : (idx_jid && strstr(idx_jid, "@s.whatsapp.net") ? idx_jid : NULL);
    if (lid[0] && target_pn) store_merge_jid(lid, target_pn);
    if (idx_jid && idx_jid[0]) { store_update_contact_name(idx_jid, name); (*updated)++; }
    if (lid[0]) store_update_contact_name(lid, name);
    if (pn[0]) store_update_contact_name(pn, name);
}

static void process_syncd_record(const uint8_t *buf, size_t len, size_t *updated) {
    const uint8_t *vw = NULL, *kw = NULL, *blob = NULL, *kid = NULL, *idx = NULL, *sval = NULL, *ca = NULL;
    size_t vwl = 0, kwl = 0, bl = 0, kl = 0, pt_len = 0, il = 0, sl = 0, cl = 0;
    if (as_read_inner(buf, len, 2, &vw, &vwl) != 0 || as_read_inner(buf, len, 3, &kw, &kwl) != 0 ||
        as_read_inner(vw, vwl, 1, &blob, &bl) != 0 || bl <= 48 ||
        as_read_inner(kw, kwl, 1, &kid, &kl) != 0) return;
    const uint8_t *kdata = as_find_key(kid, kl);
    uint8_t okm[96], *pt = NULL;
    if (!kdata || signal_hkdf_info(NULL, 0, kdata, 32, "WhatsApp Mutation Keys", okm, sizeof(okm)) != 0 ||
        signal_aes_cbc_decrypt(okm + 32, blob, blob + 16, bl - 48, &pt, &pt_len) != 0) return;
    if (as_read_inner(pt, pt_len, 1, &idx, &il) == 0 && as_read_inner(pt, pt_len, 2, &sval, &sl) == 0 &&
        as_read_inner(sval, sl, 3, &ca, &cl) == 0 && il >= 14 && strncmp((const char *)idx, "[\"contact\",\"", 12) == 0) {
        char jid[128] = {0};
        size_t i = 12, j = 0;
        while (i < il && idx[i] != '"' && j + 1 < sizeof(jid)) jid[j++] = (char)idx[i++];
        if (jid[0] && !strchr(jid, '@') && j + 16 < sizeof(jid)) snprintf(jid + j, sizeof(jid) - j, "@s.whatsapp.net");
        if (jid[0]) parse_contact_action(ca, cl, jid, updated);
    }
    free(pt);
}

static void process_blob(const uint8_t *buf, size_t len, int is_patch, size_t *updated) {
    const uint8_t *mkey = NULL, *dpath = NULL, *snap = buf;
    size_t mkl = 0, dpl = 0, snap_len = len, dl_len = 0, dec_len = 0;
    uint8_t *dl = NULL, *dec = NULL;
    if (!is_patch && as_read_inner(buf, len, 1, &mkey, &mkl) == 0 && mkl == 32 &&
        as_read_inner(buf, len, 2, &dpath, &dpl) == 0 && dpl > 0 && dpl < 255) {
        char path[256]; memcpy(path, dpath, dpl); path[dpl] = '\0';
        if (tls_http_get("mmg.whatsapp.net", 443, path, &dl, &dl_len) != 0) return;
        if (signal_decrypt_media(dl, dl_len, mkey, "WhatsApp App State Keys", &dec, &dec_len) != 0) { free(dl); return; }
        free(dl); snap = dec; snap_len = dec_len;
    }
    size_t pos = 0;
    while (pos < snap_len) {
        uint64_t tag = 0;
        if (pb_read_varint(snap, snap_len, &pos, &tag) != 0) break;
        if ((tag & 7) == 2 && (tag >> 3) == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(snap, snap_len, &pos, &blen) != 0 || pos + blen > snap_len) break;
            if (is_patch) {
                const uint8_t *rec = NULL; size_t rl = 0;
                if (as_read_inner(snap + pos, (size_t)blen, 2, &rec, &rl) == 0) process_syncd_record(rec, rl, updated);
            } else process_syncd_record(snap + pos, (size_t)blen, updated);
            pos += (size_t)blen;
        } else if (pb_skip_field(snap, snap_len, &pos, (uint8_t)(tag & 7)) != 0) break;
    }
    free(dec);
}

void wa_handle_appstate_iq(const wa_node_t *node) {
    const wa_node_t *col = wa_node_find_child(wa_node_find_child(node, "sync"), "collection");
    if (!col) return;
    size_t updated = 0;
    store_begin_batch();
    const wa_node_t *snap = wa_node_find_child(col, "snapshot");
    if (snap && snap->content && snap->content_len > 0) process_blob(snap->content, snap->content_len, 0, &updated);
    const wa_node_t *patches = wa_node_find_child(col, "patches");
    if (patches) {
        for (size_t i = 0; i < patches->child_count; ++i)
            if (patches->children[i] && patches->children[i]->content && patches->children[i]->content_len > 0)
                process_blob(patches->children[i]->content, patches->children[i]->content_len, 1, &updated);
    }
    store_end_batch();
    char msg[64]; snprintf(msg, sizeof(msg), "appstate sync: %zu contacts updated", updated);
    printf("%s\n", msg); wa_emit_log(msg); wa_emit_refresh();
}
