#include "wa.h"

#include "proto/pb.h"
#include "store/store.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define AS_KEY_FILE "appstate_keys.bin"
#define AS_MAX_KEYS 32

typedef struct {
    uint8_t id[16];
    size_t id_len;
    uint8_t data[32];
} as_key_t;

static struct {
    size_t count;
    as_key_t keys[AS_MAX_KEYS];
} g_as_keys = {0};

static int g_as_loaded = 0;

static void as_load_keys(void) {
    if (g_as_loaded) return;
    g_as_loaded = 1;
    char path[576];
    store_path(AS_KEY_FILE, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return;
    size_t n = fread(&g_as_keys, 1, sizeof(g_as_keys), f);
    fclose(f);
    if (n != sizeof(g_as_keys) || g_as_keys.count > AS_MAX_KEYS) {
        memset(&g_as_keys, 0, sizeof(g_as_keys));
    }
}

static void as_save_keys(void) {
    char path[576];
    store_path(AS_KEY_FILE, path, sizeof(path));
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); return; }
    fwrite(&g_as_keys, 1, sizeof(g_as_keys), f);
    fclose(f);
}

static void as_put_key(const uint8_t *id, size_t id_len, const uint8_t data[32]) {
    if (!id || id_len == 0 || id_len > 16) return;
    as_load_keys();
    for (size_t i = 0; i < g_as_keys.count; ++i) {
        if (g_as_keys.keys[i].id_len == id_len &&
            memcmp(g_as_keys.keys[i].id, id, id_len) == 0) {
            memcpy(g_as_keys.keys[i].data, data, 32);
            return;
        }
    }
    if (g_as_keys.count < AS_MAX_KEYS) {
        as_key_t *k = &g_as_keys.keys[g_as_keys.count++];
        memcpy(k->id, id, id_len);
        k->id_len = id_len;
        memcpy(k->data, data, 32);
    }
}

static const uint8_t *as_find_key(const uint8_t *id, size_t id_len) {
    as_load_keys();
    for (size_t i = 0; i < g_as_keys.count; ++i) {
        if (g_as_keys.keys[i].id_len == id_len &&
            memcmp(g_as_keys.keys[i].id, id, id_len) == 0) {
            return g_as_keys.keys[i].data;
        }
    }
    return NULL;
}

static int read_inner_bytes(const uint8_t *buf, size_t len, uint32_t target_field,
                            const uint8_t **out, size_t *out_len) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            if (field == target_field) { *out = buf + pos; *out_len = (size_t)blen; return 0; }
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
    }
    return -1;
}

static int parse_sync_key(const uint8_t *buf, size_t len) {
    const uint8_t *id = NULL, *data = NULL;
    size_t id_len = 0, data_len = 0, pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            if (field == 1) read_inner_bytes(buf + pos, (size_t)blen, 1, &id, &id_len);
            else if (field == 2) read_inner_bytes(buf + pos, (size_t)blen, 1, &data, &data_len);
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
    if (id && data && data_len == 32) { as_put_key(id, id_len, data); return 1; }
    return 0;
}

static int parse_key_share(const uint8_t *buf, size_t len) {
    size_t pos = 0;
    int added = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 1) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            added += parse_sync_key(buf + pos, (size_t)blen);
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
    if (added > 0) as_save_keys();
    return added > 0 ? 0 : -1;
}

int wa_handle_appstate_msg(const uint8_t *buf, size_t len) {
    if (!buf || len == 0) return -1;
    uint8_t pad = buf[len - 1];
    size_t unpadded = (pad >= 1 && pad <= 16 && pad <= len) ? (len - pad) : len;
    const uint8_t *pmsg = NULL, *kshare = NULL;
    size_t pmsg_len = 0, kshare_len = 0;
    if (read_inner_bytes(buf, unpadded, 12, &pmsg, &pmsg_len) != 0) return -1;
    if (read_inner_bytes(pmsg, pmsg_len, 7, &kshare, &kshare_len) != 0) return -1;
    return parse_key_share(kshare, kshare_len);
}

void wa_request_appstate_sync(noise_ctx_t *noise, ws_tls_t *ws) {
    as_load_keys();
    if (g_as_keys.count == 0) return;
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net");
    wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "w:sync:app:state");
    wa_node_set_attr(iq, "id", "appstate_1");

    wa_node_t *sync = wa_node_new("sync");
    wa_node_t *col = wa_node_new("collection");
    wa_node_set_attr(col, "name", "critical_unblock_low");
    wa_node_set_attr(col, "version", "0");
    wa_node_set_attr(col, "return_snapshot", "true");
    wa_node_add_child(sync, col);
    wa_node_add_child(iq, sync);

    wa_send_node(noise, ws, iq);
    wa_node_free(iq);
}

static void parse_contact_action(const uint8_t *buf, size_t len, const char *idx_jid, size_t *updated) {
    char full[128] = {0}, first[128] = {0}, lid[128] = {0}, pn[128] = {0};
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && (field == 1 || field == 2 || field == 3 || field == 5)) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            char *dst = (field == 1) ? full : (field == 2) ? first : (field == 3) ? lid : pn;
            size_t n = (size_t)blen < 127 ? (size_t)blen : 127;
            memcpy(dst, buf + pos, n);
            dst[n] = '\0';
            pos += (size_t)blen;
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

static void extract_contact_jid_from_index(const char *idx, size_t len, char *out, size_t cap) {
    out[0] = '\0';
    if (len < 14 || strncmp(idx, "[\"contact\",\"", 12) != 0) return;
    size_t i = 12, j = 0;
    while (i < len && idx[i] != '"' && j + 1 < cap) out[j++] = idx[i++];
    out[j] = '\0';
    if (out[0] && !strchr(out, '@') && j + 16 < cap) {
        snprintf(out + j, cap - j, "@s.whatsapp.net");
    }
}

static void process_syncd_record(const uint8_t *buf, size_t len, size_t *updated) {
    const uint8_t *val_wrap = NULL, *kid_wrap = NULL, *blob = NULL, *kid = NULL;
    size_t vw_len = 0, kw_len = 0, blob_len = 0, kid_len = 0;
    if (read_inner_bytes(buf, len, 2, &val_wrap, &vw_len) != 0) return;
    if (read_inner_bytes(buf, len, 3, &kid_wrap, &kw_len) != 0) return;
    if (read_inner_bytes(val_wrap, vw_len, 1, &blob, &blob_len) != 0 || blob_len <= 48) return;
    if (read_inner_bytes(kid_wrap, kw_len, 1, &kid, &kid_len) != 0) return;

    const uint8_t *kdata = as_find_key(kid, kid_len);
    if (!kdata) return;
    uint8_t okm[96];
    if (signal_hkdf_info(NULL, 0, kdata, 32, "WhatsApp Mutation Keys", okm, sizeof(okm)) != 0) return;

    uint8_t *pt = NULL;
    size_t pt_len = 0;
    if (signal_aes_cbc_decrypt(okm + 32, blob, blob + 16, blob_len - 48, &pt, &pt_len) != 0) return;

    const uint8_t *idx = NULL, *sval = NULL, *ca = NULL;
    size_t idx_len = 0, sval_len = 0, ca_len = 0;
    if (read_inner_bytes(pt, pt_len, 1, &idx, &idx_len) == 0 &&
        read_inner_bytes(pt, pt_len, 2, &sval, &sval_len) == 0 &&
        read_inner_bytes(sval, sval_len, 3, &ca, &ca_len) == 0) {
        char jid[128];
        extract_contact_jid_from_index((const char *)idx, idx_len, jid, sizeof(jid));
        if (jid[0]) parse_contact_action(ca, ca_len, jid, updated);
    }
    free(pt);
}

static void process_snapshot_bytes(const uint8_t *buf, size_t len, size_t *updated) {
    /* Check if ExternalBlobReference (field 1=mediaKey 32B, field 2=directPath) */
    const uint8_t *mkey = NULL, *dpath = NULL;
    size_t mkey_len = 0, dpath_len = 0;
    uint8_t *dl = NULL, *dec = NULL;
    size_t dl_len = 0, dec_len = 0;
    const uint8_t *snap = buf;
    size_t snap_len = len;

    if (read_inner_bytes(buf, len, 1, &mkey, &mkey_len) == 0 && mkey_len == 32 &&
        read_inner_bytes(buf, len, 2, &dpath, &dpath_len) == 0 && dpath_len > 0 && dpath_len < 255) {
        char path[256];
        memcpy(path, dpath, dpath_len);
        path[dpath_len] = '\0';
        if (tls_http_get("mmg.whatsapp.net", 443, path, &dl, &dl_len) != 0) return;
        if (signal_decrypt_media(dl, dl_len, mkey, "WhatsApp App State Keys", &dec, &dec_len) != 0) {
            free(dl);
            return;
        }
        free(dl);
        snap = dec;
        snap_len = dec_len;
    }

    size_t pos = 0;
    while (pos < snap_len) {
        uint64_t tag = 0;
        if (pb_read_varint(snap, snap_len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(snap, snap_len, &pos, &blen) != 0 || pos + blen > snap_len) break;
            process_syncd_record(snap + pos, (size_t)blen, updated);
            pos += (size_t)blen;
        } else if (pb_skip_field(snap, snap_len, &pos, wire) != 0) break;
    }
    free(dec);
}

static void process_patch_bytes(const uint8_t *buf, size_t len, size_t *updated) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) break;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2 && field == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) break;
            const uint8_t *rec = NULL;
            size_t rlen = 0;
            if (read_inner_bytes(buf + pos, (size_t)blen, 2, &rec, &rlen) == 0) {
                process_syncd_record(rec, rlen, updated);
            }
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) break;
    }
}

void wa_handle_appstate_iq(const wa_node_t *node) {
    const wa_node_t *sync = wa_node_find_child(node, "sync");
    const wa_node_t *col = wa_node_find_child(sync, "collection");
    if (!col) return;

    size_t updated = 0;
    store_begin_batch();
    const wa_node_t *snap = wa_node_find_child(col, "snapshot");
    if (snap && snap->content && snap->content_len > 0) {
        process_snapshot_bytes(snap->content, snap->content_len, &updated);
    }
    const wa_node_t *patches = wa_node_find_child(col, "patches");
    if (patches) {
        for (size_t i = 0; i < patches->child_count; ++i) {
            const wa_node_t *p = patches->children[i];
            if (p && p->content && p->content_len > 0) {
                process_patch_bytes(p->content, p->content_len, &updated);
            }
        }
    }
    store_end_batch();
    char msg[64];
    snprintf(msg, sizeof(msg), "appstate sync: %zu contacts updated", updated);
    printf("%s\n", msg);
    wa_emit_log(msg);
    wa_emit_refresh();
}
