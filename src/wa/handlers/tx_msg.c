#include "wa/internal.h"
#include "proto/protobuf/pb.h"
#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void wa_upload_prekeys(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess) {
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net");
    wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "encrypt");
    wa_node_set_attr(iq, "id", "upload_pk_1");

    uint8_t reg_be[4], kt = 0x05;
    pb_write_be32(reg_be, sess->reg_id);
    wa_node_add_child(iq, wa_make_bin_node("registration", reg_be, 4));
    wa_node_add_child(iq, wa_make_bin_node("type", &kt, 1));
    wa_node_add_child(iq, wa_make_bin_node("identity", sess->ident_kp.pub, 32));

    wa_node_t *list = wa_node_new("list");
    for (size_t i = 0; i < WA_PREKEY_COUNT; ++i) {
        wa_node_t *k = wa_node_new("key");
        uint8_t id_be[3];
        pb_write_be24(id_be, g_prekeys.keys[i].id);
        wa_node_add_child(k, wa_make_bin_node("id", id_be, 3));
        wa_node_add_child(k, wa_make_bin_node("value", g_prekeys.keys[i].kp.pub, 32));
        wa_node_add_child(list, k);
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
    wa_emit_log("uploaded 16 prekeys");
}

static int send_pb_stanza(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                          const char *to_jid, wa_signal_session_t *sig,
                          const uint8_t *pt, size_t pt_len, char *msg_id_out, size_t id_cap) {
    uint8_t *ct = NULL; size_t ct_len = 0; int is_pkmsg = 0;
    if (signal_encrypt(sig, &sess->ident_kp, sess->reg_id, pt, pt_len, &ct, &ct_len, &is_pkmsg) != 0) return -1;
    session_save_sig(to_jid, sig);
    snprintf(msg_id_out, id_cap, "3EB0%08X", wa_rand_u32());
    wa_node_t *msg = wa_node_new("message"), *parts = wa_node_new("participants"), *to_n = wa_node_new("to");
    wa_node_set_attr(msg, "id", msg_id_out); wa_node_set_attr(msg, "to", to_jid); wa_node_set_attr(msg, "type", "text");
    wa_node_set_attr(to_n, "jid", to_jid);
    wa_node_t *enc = wa_make_bin_node("enc", ct, ct_len); free(ct);
    wa_node_set_attr(enc, "v", "2"); wa_node_set_attr(enc, "type", is_pkmsg ? "pkmsg" : "msg");
    wa_node_add_child(to_n, enc); wa_node_add_child(parts, to_n);
    wa_md_append_fanout(parts, sess, to_jid, pt, pt_len);
    wa_node_add_child(msg, parts);
    if (is_pkmsg) {
        uint8_t abuf[1024]; size_t alen = session_load_adv_acc(abuf, sizeof(abuf));
        if (alen > 0) wa_node_add_child(msg, wa_make_bin_node("device-identity", abuf, alen));
    }
    wa_send_node(noise, ws, msg); wa_node_free(msg);
    return 0;
}

void wa_send_encrypted_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                            const char *to_jid, wa_signal_session_t *sig, const char *text) {
    uint8_t *pt = NULL; size_t pt_len = 0; char msg_id[32];
    if (signal_encode_text_msg(text, &pt, &pt_len) != 0) return;
    int rc = send_pb_stanza(noise, ws, sess, to_jid, sig, pt, pt_len, msg_id, sizeof(msg_id));
    free(pt);
    if (rc != 0) return;
    char lbuf[256]; snprintf(lbuf, sizeof(lbuf), "[OUT] %s: %s", to_jid, text);
    printf("%s\n", lbuf); wa_emit_log(lbuf);
    store_add_message_ex(to_jid, msg_id, 1, 0, WA_STATUS_PENDING, text);
    wa_emit_refresh();
}

void wa_send_encrypted_action(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                              const char *to_jid, wa_signal_session_t *sig, int act,
                              const char *target_id, int from_me, const char *arg) {
    uint8_t pt[1536]; size_t pt_len = 0; char msg_id[32];
    if (signal_encode_action_msg(act, to_jid, from_me, target_id, arg, pt, sizeof(pt), &pt_len) != 0) return;
    if (send_pb_stanza(noise, ws, sess, to_jid, sig, pt, pt_len, msg_id, sizeof(msg_id)) != 0) return;
    if (act == 1) {
        store_add_message_ex(to_jid, msg_id, 1, 0, WA_STATUS_PENDING, arg ? arg : "");
        store_set_msg_extra(msg_id, NULL, "Membalas pesan");
    } else if (act == 2) store_set_msg_reaction(target_id, arg);
    else store_edit_msg(target_id, act == 3 ? arg : "[Pesan dihapus]");
    wa_emit_refresh();
}
