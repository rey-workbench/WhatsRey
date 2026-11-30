#include "wa/internal.h"

#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>

void wa_send_read_receipts(noise_ctx_t *noise, ws_tls_t *ws, const char *jid) {
    if (!jid || !jid[0]) return;
    wa_chat_msg_t *ms = malloc(256 * sizeof(*ms));
    if (!ms) return;
    size_t n = store_get_messages(jid, ms, 256);
    int sent = 0;
    for (size_t i = n; i > 0 && sent < 8; --i) {
        if (!ms[i - 1].from_me && ms[i - 1].id[0] && ms[i - 1].status < WA_STATUS_READ) {
            wa_node_t *rcpt = wa_node_new("receipt");
            wa_node_set_attr(rcpt, "to", jid);
            wa_node_set_attr(rcpt, "id", ms[i - 1].id);
            wa_node_set_attr(rcpt, "type", "read");
            wa_send_node(noise, ws, rcpt);
            wa_node_free(rcpt);
            store_update_msg_status(ms[i - 1].id, WA_STATUS_READ);
            sent++;
        }
    }
    free(ms);
}

void wa_send_chatstate(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                       const char *jid, int composing) {
    if (!jid || !jid[0] || !sess || !sess->username) return;
    char me[64];
    snprintf(me, sizeof(me), "%llu:%u@s.whatsapp.net", (unsigned long long)sess->username, sess->device);
    wa_node_t *cs = wa_node_new("chatstate");
    wa_node_set_attr(cs, "from", me);
    wa_node_set_attr(cs, "to", jid);
    wa_node_add_child(cs, wa_node_new(composing ? "composing" : "paused"));
    wa_send_node(noise, ws, cs);
    wa_node_free(cs);
}

void wa_send_usync(noise_ctx_t *noise, ws_tls_t *ws, const char *jid) {
    wa_node_t *iq = wa_node_new("iq"), *us = wa_node_new("usync"), *q = wa_node_new("query");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "usync"); wa_node_set_attr(iq, "id", "usync_1");
    wa_node_set_attr(us, "sid", "1"); wa_node_set_attr(us, "mode", "query");
    wa_node_set_attr(us, "last", "true"); wa_node_set_attr(us, "index", "0"); wa_node_set_attr(us, "context", "interactive");
    wa_node_add_child(q, wa_node_new("contact")); wa_node_add_child(q, wa_node_new("status"));
    wa_node_add_child(q, wa_node_new("business")); wa_node_add_child(q, wa_node_new("lid"));
    wa_node_t *dv = wa_node_new("devices"); wa_node_set_attr(dv, "version", "2");
    wa_node_add_child(q, dv); wa_node_add_child(us, q);
    wa_node_t *lst = wa_node_new("list"), *u = wa_node_new("user"), *ct = wa_node_new("contact");
    wa_node_set_attr(u, "jid", jid); wa_node_set_attr(ct, "type", "in");
    wa_node_add_child(u, ct); wa_node_add_child(lst, u); wa_node_add_child(us, lst); wa_node_add_child(iq, us);
    wa_send_node(noise, ws, iq); wa_node_free(iq);
}

void wa_send_pp_req(noise_ctx_t *noise, ws_tls_t *ws, const char *jid) {
    char iq_id[140]; snprintf(iq_id, sizeof(iq_id), "pp_%s", jid);
    wa_node_t *iq = wa_node_new("iq"), *pic = wa_node_new("picture");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "w:profile:picture"); wa_node_set_attr(iq, "id", iq_id); wa_node_set_attr(iq, "target", jid);
    wa_node_set_attr(pic, "type", "preview"); wa_node_set_attr(pic, "query", "url");
    wa_node_add_child(iq, pic); wa_send_node(noise, ws, iq); wa_node_free(iq);
}
