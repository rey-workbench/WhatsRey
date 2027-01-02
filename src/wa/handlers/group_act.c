#include "wa/internal.h"
#include "store/store.h"
#include "crypto/signal/sender_key.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void wa_send_group_action(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                          const char *group_jid, int act, const char *target_id,
                          int from_me, const char *arg) {
    wa_sender_key_t sk;
    if (session_load_sk(group_jid, "me", &sk) != 0 && signal_sk_keygen(&sk) != 0) return;
    uint8_t pt[1536], *ct = NULL; size_t pt_len = 0, ct_len = 0; char pj[64], qt[256] = "";
    const char *rj = (act == 1 && from_me && sess->username)
        ? (snprintf(pj, sizeof(pj), "%llu@s.whatsapp.net", (unsigned long long)sess->username), pj)
        : group_jid;
    if (act == 1 && target_id && target_id[0]) {
        wa_chat_msg_t *ms = malloc(256 * sizeof(*ms));
        size_t n = ms ? store_get_messages(group_jid, ms, 256) : 0;
        for (size_t i = n; i > 0; --i)
            if (strcmp(ms[i - 1].id, target_id) == 0) { snprintf(qt, sizeof(qt), "%.255s", ms[i - 1].text); break; }
        free(ms);
    }
    int rc = (act == 1) ? signal_encode_reply_msg(rj, from_me, target_id, arg, qt, pt, sizeof(pt), &pt_len)
                        : signal_encode_action_msg(act, rj, from_me, target_id, arg, pt, sizeof(pt), &pt_len);
    if (rc != 0 || signal_sk_encrypt(&sk, pt, pt_len, &ct, &ct_len) != 0) return;
    session_save_sk(group_jid, "me", &sk);

    char msg_id[32]; snprintf(msg_id, sizeof(msg_id), "3EB0%08X", wa_rand_u32());
    wa_node_t *msg = wa_node_new("message");
    wa_node_set_attr(msg, "id", msg_id); wa_node_set_attr(msg, "to", group_jid);
    wa_node_set_attr(msg, "type", act == 2 ? "reaction" : "text");
    if (act == 3 || act == 4) wa_node_set_attr(msg, "edit", act == 4 ? "7" : "1");
    wa_node_t *enc = wa_make_bin_node("enc", ct, ct_len); free(ct);
    wa_node_set_attr(enc, "v", "2"); wa_node_set_attr(enc, "type", "skmsg");
    wa_node_add_child(msg, enc);
    wa_send_node(noise, ws, msg); wa_node_free(msg);

    if (act == 1) {
        store_add_message_ex(group_jid, msg_id, 1, 0, WA_STATUS_PENDING, arg ? arg : "");
        store_set_msg_extra(msg_id, NULL, target_id && target_id[0] ? target_id : "Membalas pesan");
    } else if (act == 2) store_set_msg_reaction(target_id, arg);
    else store_edit_msg(target_id, act == 3 ? arg : "[Pesan dihapus]");
    wa_emit_refresh();
}
