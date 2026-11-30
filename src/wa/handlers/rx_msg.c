#include "wa/internal.h"

#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void wa_handle_incoming_message(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                                const wa_session_t *sess) {
    const char *from = wa_node_get_attr(node, "from");
    const char *msg_id = wa_node_get_attr(node, "id");
    const char *part = wa_node_get_attr(node, "participant");
    const char *notify = wa_node_get_attr(node, "notify");
    const char *ts_str = wa_node_get_attr(node, "t");
    const char *sender_pn = wa_node_get_attr(node, "sender_pn");
    const char *sender = part ? part : from;
    if (!from || !msg_id || !sender) return;
    if (strstr(from, "status@broadcast") || strstr(from, "@newsletter")) return;

    int64_t ts = ts_str ? atoll(ts_str) : 0;
    const char *chat_jid = (sender_pn && sender_pn[0] && !part) ? sender_pn : from;
    if (sender_pn && sender_pn[0] && !part && strcmp(from, sender_pn) != 0)
        store_merge_jid(from, sender_pn);

    wa_node_t *rcpt = wa_node_new("receipt");
    wa_node_set_attr(rcpt, "to", from); wa_node_set_attr(rcpt, "id", msg_id);
    wa_node_set_attr(rcpt, "type", "delivery");
    if (part) wa_node_set_attr(rcpt, "participant", part);
    wa_send_node(noise, ws, rcpt); wa_node_free(rcpt);

    const wa_node_t *enc = wa_node_find_child(node, "enc");
    if (!enc || !enc->content || enc->content_len == 0) return;
    const char *etype = wa_node_get_attr(enc, "type");
    if (!etype) return;

    wa_signal_session_t sig = {0};
    uint8_t *pt = NULL;
    size_t pt_len = 0;
    int rc = -1;
    if (strcmp(etype, "pkmsg") == 0) {
        rc = signal_decrypt_pkmsg(&sig, &sess->ident_kp, &sess->skey_kp,
                                  g_prekeys.keys, WA_PREKEY_COUNT,
                                  enc->content, enc->content_len, &pt, &pt_len);
    } else if (strcmp(etype, "msg") == 0 && session_load_sig(sender, &sig) == 0) {
        rc = signal_decrypt_msg(&sig, &sess->ident_kp, enc->content, enc->content_len, &pt, &pt_len);
    }

    if (rc == 0) {
        session_save_sig(sender, &sig);
        char text[512], dest_jid[128] = {0};
        int from_me = (signal_extract_device_sent_jid(pt, pt_len, dest_jid, sizeof(dest_jid)) == 0);
        const char *target = from_me ? dest_jid : chat_jid;
        if (signal_decode_text_msg(pt, pt_len, text, sizeof(text)) == 0) {
            if (!from_me) store_upsert_contact(target, notify);
            store_add_message_ex(target, msg_id, from_me, ts, from_me ? WA_STATUS_SERVER_ACK : 0, text);
            wa_emit_refresh();
        } else {
            wa_history_notif_t hn;
            if (signal_extract_history_notif(pt, pt_len, &hn) == 0) wa_process_history_sync(&hn);
            else if (wa_handle_appstate_msg(pt, pt_len) == 0) wa_request_appstate_sync(noise, ws);
        }
        free(pt);
    }
}
