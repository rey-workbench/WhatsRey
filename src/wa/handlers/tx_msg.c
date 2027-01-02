#include "wa/internal.h"
#include "proto/protobuf/pb.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void wa_upload_prekeys(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess) {
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "encrypt"); wa_node_set_attr(iq, "id", "upload_pk_1");

    uint8_t reg_be[4], kt = 0x05;
    pb_write_be32(reg_be, sess->reg_id);
    wa_node_add_child(iq, wa_make_bin_node("registration", reg_be, 4)); wa_node_add_child(iq, wa_make_bin_node("type", &kt, 1)); wa_node_add_child(iq, wa_make_bin_node("identity", sess->ident_kp.pub, 32));
    wa_node_t *list = wa_node_new("list");
    for (size_t i = 0; i < WA_PREKEY_COUNT; ++i) {
        wa_node_t *k = wa_node_new("key"); uint8_t id_be[3]; pb_write_be24(id_be, g_prekeys.keys[i].id);
        wa_node_add_child(k, wa_make_bin_node("id", id_be, 3)); wa_node_add_child(k, wa_make_bin_node("value", g_prekeys.keys[i].kp.pub, 32)); wa_node_add_child(list, k);
    }
    wa_node_add_child(iq, list);
    uint8_t skey_msg[33], skey_sig[64], sid_be[3];
    skey_msg[0] = 0x05;
    memcpy(skey_msg + 1, sess->skey_kp.pub, 32);
    noise_xeddsa_sign(sess->ident_kp.priv, skey_msg, sizeof(skey_msg), skey_sig);

    wa_node_t *skey = wa_node_new("skey");
    pb_write_be24(sid_be, sess->skey_id);
    wa_node_add_child(skey, wa_make_bin_node("id", sid_be, 3));
    wa_node_add_child(skey, wa_make_bin_node("value", sess->skey_kp.pub, 32));
    wa_node_add_child(skey, wa_make_bin_node("signature", skey_sig, 64));
    wa_node_add_child(iq, skey);

    wa_send_node(noise, ws, iq);
    wa_node_free(iq);
    g_prekeys.uploaded = 1;
    session_save_prekeys();
    LOG_I("signal", "uploaded %d prekeys", WA_PREKEY_COUNT);
}

static int send_pb_stanza(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                          const char *to_jid, wa_signal_session_t *sig, const char *mtype, const char *edit_attr,
                          const uint8_t *pt, size_t pt_len, char *msg_id_out, size_t id_cap) {
    uint8_t *ct = NULL; size_t ct_len = 0; int is_pkmsg = 0;
    if (signal_encrypt(sig, &sess->ident_kp, sess->reg_id, pt, pt_len, &ct, &ct_len, &is_pkmsg) != 0) return -1;
    session_save_sig(to_jid, sig);
    if (!msg_id_out[0]) snprintf(msg_id_out, id_cap, "3EB0%08X", wa_rand_u32());
    const char *wire_to = hist_pn_to_lid(to_jid); if (!wire_to) wire_to = to_jid;
    wa_node_t *msg = wa_node_new("message"), *parts = wa_node_new("participants");
    wa_node_set_attr(msg, "id", msg_id_out); wa_node_set_attr(msg, "to", wire_to); wa_node_set_attr(msg, "type", mtype); if (edit_attr) wa_node_set_attr(msg, "edit", edit_attr);
    wa_node_add_child(parts, wa_make_enc_to_node(wire_to, ct, ct_len, is_pkmsg));
    free(ct);
    wa_md_append_fanout(parts, sess, to_jid, pt, pt_len);
    wa_node_add_child(msg, parts);
    for (size_t i = 0; !is_pkmsg && i < parts->child_count; ++i) {
        const char *et = wa_node_get_attr(wa_node_find_child(parts->children[i], "enc"), "type");
        if (et && strcmp(et, "pkmsg") == 0) is_pkmsg = 1;
    }
    if (is_pkmsg) {
        uint8_t abuf[1024]; size_t alen = session_load_adv_acc(abuf, sizeof(abuf));
        if (alen > 0) wa_node_add_child(msg, wa_make_bin_node("device-identity", abuf, alen));
    }
    wa_send_node(noise, ws, msg); wa_node_free(msg);
    return 0;
}

static void send_text_id(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                         const char *to_jid, wa_signal_session_t *sig, const char *resend_id, const char *text) {
    uint8_t *pt = NULL; size_t pt_len = 0; char msg_id[32] = {0};
    if (resend_id && resend_id[0]) snprintf(msg_id, sizeof(msg_id), "%s", resend_id);
    if (signal_encode_text_msg(text, &pt, &pt_len) != 0) return;
    int rc = send_pb_stanza(noise, ws, sess, to_jid, sig, "text", NULL, pt, pt_len, msg_id, sizeof(msg_id));
    free(pt);
    if (rc != 0 || (resend_id && resend_id[0])) return;
    wa_note_tx(msg_id, to_jid, text); LOG_I("tx", "%s: %s", to_jid, text);
    store_add_message_ex(to_jid, msg_id, 1, 0, WA_STATUS_PENDING, text); wa_emit_refresh();
}
void wa_send_encrypted_text(noise_ctx_t *n, ws_tls_t *w, const wa_session_t *s, const char *j, wa_signal_session_t *g, const char *t) { send_text_id(n, w, s, j, g, NULL, t); }
void wa_resend_encrypted_text(noise_ctx_t *n, ws_tls_t *w, const wa_session_t *s, const char *j, wa_signal_session_t *g, const char *id, const char *t) { send_text_id(n, w, s, j, g, id, t); }

void wa_send_encrypted_action(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                              const char *to_jid, wa_signal_session_t *sig, int act,
                              const char *target_id, int from_me, const char *arg) {
    uint8_t pt[1536]; size_t pt_len = 0; char msg_id[32] = {0}, pj[64], qt[256] = "";
    const char *rj = (act == 1 && from_me && sess->username) ? (snprintf(pj, sizeof(pj), "%llu@s.whatsapp.net", (unsigned long long)sess->username), pj) : to_jid;
    if (act == 1 && target_id && target_id[0]) {
        wa_chat_msg_t *ms = malloc(256 * sizeof(*ms)); size_t n = ms ? store_get_messages(to_jid, ms, 256) : 0;
        for (size_t i = n; i > 0; --i) if (strcmp(ms[i - 1].id, target_id) == 0) { snprintf(qt, sizeof(qt), "%.255s", ms[i - 1].text); break; }
        free(ms);
    }
    int rc = (act == 1) ? signal_encode_reply_msg(rj, from_me, target_id, arg, qt, pt, sizeof(pt), &pt_len)
                        : signal_encode_action_msg(act, rj, from_me, target_id, arg, pt, sizeof(pt), &pt_len);
    const char *ea = (act == 4) ? "7" : (act == 3 ? "1" : NULL);
    if (rc != 0 || send_pb_stanza(noise, ws, sess, to_jid, sig, act == 2 ? "reaction" : "text", ea, pt, pt_len, msg_id, sizeof(msg_id)) != 0) return;
    if (act == 1) {
        store_add_message_ex(to_jid, msg_id, 1, 0, WA_STATUS_PENDING, arg ? arg : "");
        store_set_msg_extra(msg_id, NULL, target_id && target_id[0] ? target_id : "Membalas pesan");
    } else if (act == 2) store_set_msg_reaction(target_id, arg);
    else store_edit_msg(target_id, act == 3 ? arg : "[Pesan dihapus]");
    wa_emit_refresh();
}
