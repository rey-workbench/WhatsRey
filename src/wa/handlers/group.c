#include "wa/internal.h"
#include "store/store.h"
#include "crypto/signal/sender_key.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char gid[128]; char members[32][96]; size_t count; } grp_cache_t;
static grp_cache_t g_grps[16] = {0};

static grp_cache_t *find_or_alloc_grp(const char *gid) {
    for (int i = 0; i < 16; ++i) if (strcmp(g_grps[i].gid, gid) == 0) return &g_grps[i];
    for (int i = 0; i < 16; ++i) if (!g_grps[i].gid[0]) { snprintf(g_grps[i].gid, 128, "%s", gid); return &g_grps[i]; }
    return &g_grps[0];
}

void wa_send_group_meta(noise_ctx_t *noise, ws_tls_t *ws, const char *group_jid) {
    if (!group_jid || !strstr(group_jid, "@g.us")) return;
    char id[144]; snprintf(id, sizeof(id), "gmeta_%s", group_jid);
    wa_node_t *iq = wa_node_new("iq"), *q = wa_node_new("query");
    wa_node_set_attr(iq, "to", group_jid); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "w:g2"); wa_node_set_attr(iq, "id", id);
    wa_node_set_attr(q, "request", "interactive");
    wa_node_add_child(iq, q); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

void wa_handle_group_meta_iq(const wa_node_t *node) {
    const wa_node_t *g = wa_node_find_child(node, "group");
    if (!g) return;
    const char *id = wa_node_get_attr(g, "id"), *subj = wa_node_get_attr(g, "subject");
    if (!id) return;
    char gid[128]; snprintf(gid, sizeof(gid), strchr(id, '@') ? "%s" : "%s@g.us", id);
    if (subj && subj[0]) store_upsert_contact(gid, subj);
    grp_cache_t *gc = find_or_alloc_grp(gid);
    gc->count = 0;
    for (size_t i = 0; i < g->child_count && gc->count < 32; ++i) {
        const wa_node_t *c = g->children[i];
        if (strcmp(c->tag, "participant") == 0) {
            const char *pj = wa_node_get_attr(c, "jid");
            if (pj && pj[0]) snprintf(gc->members[gc->count++], 96, "%s", pj);
        }
    }
    wa_emit_refresh();
}

void wa_send_group_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                        const char *group_jid, const char *text) {
    wa_sender_key_t sk;
    if (session_load_sk(group_jid, "me", &sk) != 0) {
        if (signal_sk_keygen(&sk) != 0) return;
    }
    uint8_t *pt = NULL, *ct = NULL, *dist = NULL; size_t pt_len = 0, ct_len = 0, dlen = 0;
    if (signal_encode_text_msg(text, &pt, &pt_len) != 0) return;
    int rc = signal_sk_encrypt(&sk, pt, pt_len, &ct, &ct_len);
    free(pt);
    if (rc != 0) return;
    session_save_sk(group_jid, "me", &sk);

    char msg_id[32]; snprintf(msg_id, sizeof(msg_id), "3EB0%08X", wa_rand_u32());
    wa_node_t *msg = wa_node_new("message");
    wa_node_set_attr(msg, "id", msg_id); wa_node_set_attr(msg, "to", group_jid); wa_node_set_attr(msg, "type", "text");
    wa_node_t *enc = wa_make_bin_node("enc", ct, ct_len); free(ct);
    wa_node_set_attr(enc, "v", "2"); wa_node_set_attr(enc, "type", "skmsg");
    wa_node_add_child(msg, enc);

    grp_cache_t *gc = find_or_alloc_grp(group_jid);
    if (gc->count > 0 && signal_sk_encode_dist(&sk, group_jid, &dist, &dlen) == 0) {
        wa_node_t *parts = wa_node_new("participants");
        for (size_t i = 0; i < gc->count; ++i) {
            wa_signal_session_t sig; uint8_t *dct = NULL; size_t dcl = 0; int pk = 0;
            if (session_load_sig(gc->members[i], &sig) != 0) continue;
            if (signal_encrypt(&sig, &sess->ident_kp, sess->reg_id, dist, dlen, &dct, &dcl, &pk) == 0) {
                session_save_sig(gc->members[i], &sig);
                wa_node_t *tn = wa_node_new("to"), *de = wa_make_bin_node("enc", dct, dcl); free(dct);
                wa_node_set_attr(tn, "jid", gc->members[i]);
                wa_node_set_attr(de, "v", "2"); wa_node_set_attr(de, "type", pk ? "pkmsg" : "msg");
                wa_node_add_child(tn, de); wa_node_add_child(parts, tn);
            }
        }
        if (parts->child_count > 0) wa_node_add_child(msg, parts); else wa_node_free(parts);
        free(dist);
    }
    wa_send_node(noise, ws, msg); wa_node_free(msg);
    store_add_message_ex(group_jid, msg_id, 1, 0, WA_STATUS_PENDING, text);
    wa_emit_refresh();
}
