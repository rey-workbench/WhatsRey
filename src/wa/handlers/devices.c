#include "wa/internal.h"
#include "store/store.h"
#include "proto/protobuf/pb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { char jid[128]; char devs[8][96]; size_t count; } md_entry_t;
static md_entry_t g_md[32] = {0};
static int g_md_loaded = 0;
static void md_load(void) { if (!g_md_loaded) { g_md_loaded = 1; kv_get("md_devs", g_md, sizeof(g_md), NULL); } }

void wa_md_set_devices(const char *jid, const char devs[][96], size_t n) {
    if (!jid || !jid[0]) return;
    md_load(); md_entry_t *e = NULL;
    for (int i = 0; i < 32; ++i) if (strcmp(g_md[i].jid, jid) == 0) { e = &g_md[i]; break; }
    if (!e) for (int i = 0; i < 32; ++i) if (!g_md[i].jid[0]) { e = &g_md[i]; break; }
    if (!e) e = &g_md[0];
    snprintf(e->jid, sizeof(e->jid), "%s", jid); e->count = n > 8 ? 8 : n;
    for (size_t i = 0; i < e->count; ++i) snprintf(e->devs[i], 96, "%s", devs[i]);
    kv_put("md_devs", g_md, sizeof(g_md));
}
void wa_md_add_device(const char *jid, const char *dev) {
    if (!jid || !jid[0] || !dev || !dev[0]) return;
    char devs[8][96]; size_t n = wa_md_get_devices(jid, devs, 8);
    for (size_t i = 0; i < n; ++i) if (strcmp(devs[i], dev) == 0) return;
    if (n < 8) { snprintf(devs[n++], 96, "%s", dev); wa_md_set_devices(jid, devs, n); }
}
size_t wa_md_get_devices(const char *jid, char out[][96], size_t max_n) {
    if (!jid || !jid[0]) return 0;
    md_load();
    for (int i = 0; i < 32; ++i) if (strcmp(g_md[i].jid, jid) == 0) {
        size_t n = g_md[i].count < max_n ? g_md[i].count : max_n;
        for (size_t j = 0; j < n; ++j) snprintf(out[j], 96, "%s", g_md[i].devs[j]);
        return n;
    }
    return 0;
}
void wa_md_ensure_self(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *lid_attr) {
    if (!sess->username) return;
    char me[64], olid[64] = {0}; snprintf(me, sizeof(me), "%llu@s.whatsapp.net", (unsigned long long)sess->username);
    if (lid_attr && lid_attr[0]) {
        snprintf(olid, sizeof(olid), "%s", lid_attr);
        char *c = strchr(olid, ':'), *a = strchr(olid, '@');
        if (c && a && c < a) memmove(c, a, strlen(a) + 1);
        hist_lid_add(olid, me);
    }
    wa_signal_session_t msig;
    if (session_load_sig(me, &msig) == 0) return;
    wa_node_t *iq = wa_node_new("iq"), *ky = wa_node_new("key"), *us = wa_node_new("user");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "encrypt"); wa_node_set_attr(iq, "id", "getkey_self");
    wa_node_set_attr(us, "jid", olid[0] ? olid : me); wa_node_add_child(ky, us); wa_node_add_child(iq, ky);
    wa_send_node(noise, ws, iq); wa_node_free(iq);
}
static void append_self_fanout(wa_node_t *parts, const wa_session_t *sess, const char *to_jid,
                               const uint8_t *pt, size_t pt_len, int is_lid) {
    if (!sess->username || !pt_len) return;
    char me[64]; snprintf(me, sizeof(me), "%llu@s.whatsapp.net", (unsigned long long)sess->username);
    const char *me_wire = is_lid ? hist_pn_to_lid(me) : me;
    wa_signal_session_t msig;
    if (!me_wire || strcmp(me, to_jid) == 0) return;
    if (session_load_sig(me_wire, &msig) != 0 && session_load_sig(me, &msig) != 0) return;
    uint8_t pad = pt[pt_len - 1], p1 = 0x01, *ct = NULL;
    size_t raw_len = (pad >= 1 && pad <= 16 && pad <= pt_len) ? (pt_len - pad) : pt_len, cl = 0;
    pb_buf_t dsm, wrap; pb_buf_init(&dsm); pb_buf_init(&wrap);
    pb_write_string(&dsm, 1, to_jid); pb_write_bytes(&dsm, 2, pt, raw_len);
    pb_write_bytes(&wrap, 31, dsm.data, dsm.len); pb_buf_append(&wrap, &p1, 1);
    int pk = 0;
    if (signal_encrypt(&msig, &sess->ident_kp, sess->reg_id, wrap.data, wrap.len, &ct, &cl, &pk) == 0) {
        session_save_sig(me_wire, &msig); wa_node_add_child(parts, wa_make_enc_to_node(me_wire, ct, cl, pk)); free(ct);
    }
    pb_buf_free(&dsm); pb_buf_free(&wrap);
}
void wa_md_fetch_devs(noise_ctx_t *noise, ws_tls_t *ws, const char *to_jid) {
    char devs[8][96]; size_t dn = wa_md_get_devices(to_jid, devs, 8), miss = 0;
    if (!dn) return;
    wa_node_t *iq = wa_node_new("iq"), *ky = wa_node_new("key");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "encrypt"); wa_node_set_attr(iq, "id", "getkey_self");
    for (size_t i = 0; i < dn; ++i) {
        wa_signal_session_t dsig;
        if (session_load_sig(devs[i], &dsig) != 0) { wa_node_t *u = wa_node_new("user"); wa_node_set_attr(u, "jid", devs[i]); wa_node_add_child(ky, u); miss++; }
    }
    if (miss) { wa_node_add_child(iq, ky); wa_send_node(noise, ws, iq); } else wa_node_free(ky);
    wa_node_free(iq);
}

void wa_md_append_fanout(wa_node_t *parts, const wa_session_t *sess, const char *to_jid,
                         const uint8_t *pt, size_t pt_len) {
    int is_lid = (hist_pn_to_lid(to_jid) != NULL || strstr(to_jid, "@lid") != NULL);
    append_self_fanout(parts, sess, to_jid, pt, pt_len, is_lid);
    char devs[8][96]; size_t dn = wa_md_get_devices(to_jid, devs, 8);
    for (size_t i = 0; i < dn; ++i) {
        if (is_lid != (strstr(devs[i], "@lid") != NULL)) continue;
        wa_signal_session_t dsig; uint8_t *dct = NULL; size_t dcl = 0; int dpk = 0;
        if (session_load_sig(devs[i], &dsig) == 0 && signal_encrypt(&dsig, &sess->ident_kp, sess->reg_id, pt, pt_len, &dct, &dcl, &dpk) == 0) {
            session_save_sig(devs[i], &dsig); wa_node_add_child(parts, wa_make_enc_to_node(devs[i], dct, dcl, dpk)); free(dct);
        }
    }
}
