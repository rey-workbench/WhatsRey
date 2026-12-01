#include "wa/internal.h"
#include "store/store.h"
#include "crypto/signal/sender_key.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct { int active; char gid[128], text[1024]; } g_grp_pending = {0};
static void queue_grp_pending(const char *gid, const char *text) {
    g_grp_pending.active = 1;
    snprintf(g_grp_pending.gid, sizeof(g_grp_pending.gid), "%s", gid);
    snprintf(g_grp_pending.text, sizeof(g_grp_pending.text), "%s", text);
}
static size_t collect_targets(const wa_grp_cache_t *gc, const wa_session_t *sess, char out[][96], size_t max_n) {
    size_t n = 0;
    if (gc->count == 0) return 0;
    if (sess->username && !strstr(gc->members[0], "@lid") && n < max_n)
        snprintf(out[n++], 96, "%llu@s.whatsapp.net", (unsigned long long)sess->username);
    for (size_t i = 0; i < gc->count && n < max_n; ++i) {
        snprintf(out[n++], 96, "%.95s", gc->members[i]);
        char devs[8][96]; size_t dn = wa_md_get_devices(gc->members[i], devs, 8);
        for (size_t k = 0; k < dn && n < max_n; ++k) snprintf(out[n++], 96, "%.95s", devs[k]);
    }
    return n;
}

static void send_group_now(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                           const char *group_jid, const char *text, int fetch_missing) {
    wa_grp_cache_t *gc = wa_group_find(group_jid);
    if (gc->count == 0 && fetch_missing && !g_grp_pending.active) {
        queue_grp_pending(group_jid, text); wa_send_group_meta(noise, ws, group_jid); return;
    }
    char tgts[128][96]; size_t tn = collect_targets(gc, sess, tgts, 128);
    if (fetch_missing && tn > 0) {
        wa_node_t *iq = wa_node_new("iq"), *ky = wa_node_new("key");
        wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
        wa_node_set_attr(iq, "xmlns", "encrypt"); wa_node_set_attr(iq, "id", "getkey_grp");
        for (size_t i = 0; i < tn; ++i) {
            wa_signal_session_t sig;
            if (session_load_sig(tgts[i], &sig) != 0) {
                wa_node_t *us = wa_node_new("user"); wa_node_set_attr(us, "jid", tgts[i]);
                wa_node_add_child(ky, us);
            }
        }
        if (ky->child_count > 0 && !g_grp_pending.active) {
            queue_grp_pending(group_jid, text);
            wa_node_add_child(iq, ky); wa_send_node(noise, ws, iq); wa_node_free(iq); return;
        }
        wa_node_free(ky); wa_node_free(iq);
    }

    wa_sender_key_t sk;
    if (session_load_sk(group_jid, "me", &sk) != 0 && signal_sk_keygen(&sk) != 0) return;
    uint8_t *pt = NULL, *ct = NULL, *dist = NULL; size_t pt_len = 0, ct_len = 0, dlen = 0;
    if (signal_encode_text_msg(text, &pt, &pt_len) != 0) return;
    int rc = signal_sk_encrypt(&sk, pt, pt_len, &ct, &ct_len); free(pt);
    if (rc != 0) return;
    session_save_sk(group_jid, "me", &sk);

    char msg_id[32]; snprintf(msg_id, sizeof(msg_id), "3EB0%08X", wa_rand_u32());
    wa_node_t *msg = wa_node_new("message");
    wa_node_set_attr(msg, "id", msg_id); wa_node_set_attr(msg, "to", group_jid); wa_node_set_attr(msg, "type", "text");
    wa_node_t *enc = wa_make_bin_node("enc", ct, ct_len); free(ct);
    wa_node_set_attr(enc, "v", "2"); wa_node_set_attr(enc, "type", "skmsg");
    wa_node_add_child(msg, enc);

    int any_pk = 0;
    if (tn > 0 && signal_sk_encode_dist(&sk, group_jid, &dist, &dlen) == 0) {
        wa_node_t *parts = wa_node_new("participants");
        for (size_t i = 0; i < tn; ++i) {
            wa_signal_session_t sig; uint8_t *dct = NULL; size_t dcl = 0; int pk = 0;
            if (session_load_sig(tgts[i], &sig) != 0) continue;
            if (signal_encrypt(&sig, &sess->ident_kp, sess->reg_id, dist, dlen, &dct, &dcl, &pk) == 0) {
                session_save_sig(tgts[i], &sig);
                wa_node_add_child(parts, wa_make_enc_to_node(tgts[i], dct, dcl, pk));
                if (pk) any_pk = 1;
                free(dct);
            }
        }
        if (parts->child_count > 0) wa_node_add_child(msg, parts); else wa_node_free(parts);
        free(dist);
    }
    if (any_pk) {
        uint8_t abuf[1024]; size_t alen = session_load_adv_acc(abuf, sizeof(abuf));
        if (alen > 0) wa_node_add_child(msg, wa_make_bin_node("device-identity", abuf, alen));
    }
    wa_send_node(noise, ws, msg); wa_node_free(msg);
    store_add_message_ex(group_jid, msg_id, 1, 0, WA_STATUS_PENDING, text);
    wa_emit_refresh();
}

void wa_send_group_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                        const char *group_jid, const char *text) {
    send_group_now(noise, ws, sess, group_jid, text, 1);
}

void wa_group_flush_pending(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, int fetch_missing) {
    if (!g_grp_pending.active) return;
    g_grp_pending.active = 0;
    send_group_now(noise, ws, sess, g_grp_pending.gid, g_grp_pending.text, fetch_missing);
}
