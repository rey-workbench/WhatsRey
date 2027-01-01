#include "wa/internal.h"
#include "proto/protobuf/pb.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void wa_send_status_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *text) {
    if (!text || !text[0] || !sess->username) return;
    char msg_id[32], me[64];
    snprintf(msg_id, sizeof(msg_id), "3EB0%08X", wa_rand_u32());
    snprintf(me, sizeof(me), "%llu@s.whatsapp.net", (unsigned long long)sess->username);
    uint8_t *pt = NULL; size_t pt_len = 0;
    if (signal_encode_text_msg(text, &pt, &pt_len) != 0) return;
    wa_node_t *msg = wa_node_new("message"), *parts = wa_node_new("participants");
    wa_node_set_attr(msg, "id", msg_id); wa_node_set_attr(msg, "to", "status@broadcast"); wa_node_set_attr(msg, "type", "text");
    wa_signal_session_t sig; uint8_t *ct = NULL; size_t cl = 0; int pk = 0;
    if (session_load_sig(me, &sig) == 0 && signal_encrypt(&sig, &sess->ident_kp, sess->reg_id, pt, pt_len, &ct, &cl, &pk) == 0) {
        session_save_sig(me, &sig); wa_node_add_child(parts, wa_make_enc_to_node(me, ct, cl, pk)); free(ct);
    }
    wa_node_add_child(msg, parts); wa_send_node(noise, ws, msg); wa_node_free(msg); free(pt);
    store_add_message_ex("status@broadcast", msg_id, 1, 0, WA_STATUS_PENDING, text);
    store_set_msg_sender(msg_id, "Status saya"); wa_emit_refresh();
    LOG_I("status", "posted text status (%s)", msg_id);
}

void wa_send_community_subgroups(noise_ctx_t *noise, ws_tls_t *ws, const char *gid) {
    if (!gid || !strstr(gid, "@g.us")) return;
    char id[144]; snprintf(id, sizeof(id), "csub_%s", gid);
    wa_node_t *iq = wa_node_new("iq"), *sg = wa_node_new("sub_groups");
    wa_node_set_attr(iq, "to", gid); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "w:g2"); wa_node_set_attr(iq, "id", id);
    wa_node_add_child(iq, sg); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

void wa_send_newsletter_follow(noise_ctx_t *noise, ws_tls_t *ws, const char *jid, int follow) {
    if (!jid || !strstr(jid, "@newsletter")) return;
    char q[256], id[32];
    snprintf(id, sizeof(id), "mex_%08X", wa_rand_u32());
    snprintf(q, sizeof(q), "{\"variables\":{\"newsletter_id\":\"%s\"}}", jid);
    wa_node_t *iq = wa_node_new("iq"), *qn = wa_make_bin_node("query", (const uint8_t *)q, strlen(q));
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "w:mex"); wa_node_set_attr(iq, "id", id);
    wa_node_set_attr(qn, "query_id", follow ? "9926858900771186" : "7238632346214362");
    wa_node_add_child(iq, qn); wa_send_node(noise, ws, iq); wa_node_free(iq);
    LOG_I("channel", "%s %s", follow ? "follow" : "unfollow", jid);
}
