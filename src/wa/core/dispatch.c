#include "wa/internal.h"
#include "config/app.h"
#include <stdio.h>
#include <string.h>
static void handle_success(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, const wa_session_t *sess) {
    char jid_buf[64];
    snprintf(jid_buf, sizeof(jid_buf), "%llu:%u@s.whatsapp.net", (unsigned long long)sess->username, sess->device);
    wa_emit_state("CONNECTED", jid_buf);
    session_load_or_init_prekeys();
    if (!g_prekeys.uploaded) wa_upload_prekeys(noise, ws, sess);
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "passive"); wa_node_set_attr(iq, "id", "active_1");
    wa_node_add_child(iq, wa_node_new("active")); wa_send_node(noise, ws, iq); wa_node_free(iq);
    wa_node_t *pr = wa_node_new("presence");
    wa_node_set_attr(pr, "type", "available"); wa_node_set_attr(pr, "name", APP_NAME);
    wa_send_node(noise, ws, pr); wa_node_free(pr);
    LOG_I("wa", "logged in (%s)", jid_buf); wa_request_appstate_sync(noise, ws); wa_request_media_conn(noise, ws); wa_md_ensure_self(noise, ws, sess, wa_node_get_attr(node, "lid")); wa_prefetch_start();
}
static void handle_stanza_ack(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, const wa_session_t *sess) {
    const char *id = wa_node_get_attr(node, "id"), *from = wa_node_get_attr(node, "from");
    const char *stype = wa_node_get_attr(node, "type"), *part = wa_node_get_attr(node, "participant");
    if (id && from) {
        wa_node_t *ack = wa_node_new("ack");
        wa_node_set_attr(ack, "id", id); wa_node_set_attr(ack, "to", from); wa_node_set_attr(ack, "class", node->tag);
        if (stype) wa_node_set_attr(ack, "type", stype);
        if (part) wa_node_set_attr(ack, "participant", part);
        wa_send_node(noise, ws, ack); wa_node_free(ack);
    }
    if (strcmp(node->tag, "notification") == 0 && stype && strcmp(stype, "encrypt") == 0)
        wa_upload_prekeys(noise, ws, sess);
    if (strcmp(node->tag, "notification") == 0 && stype && strcmp(stype, "server_sync") == 0) {
        for (size_t i = 0; i < node->child_count; ++i) {
            const char *cname = wa_node_get_attr(node->children[i], "name");
            if (cname && strcmp(cname, "critical_unblock_low") == 0) {
                wa_request_appstate_sync(noise, ws);
                break;
            }
        }
    }
}

int wa_handle_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, wa_session_t *sess) {
    wa_node_dump(node, 0);
    if (strcmp(node->tag, "failure") == 0) {
        const char *r = wa_node_get_attr(node, "reason");
        if (r && (!strcmp(r, "401") || !strcmp(r, "403"))) {
            int had = (sess->username != 0); session_clear();
            wa_emit_state(had ? "RESET" : "DISCONNECTED", had ? "logged out, re-pairing" : "rejected during pairing"); return had ? 1 : 2;
        }
        wa_emit_state("DISCONNECTED", (r && !strcmp(r, "405")) ? "client outdated (405)" : "login failed");
        return 2;
    }
    if (strcmp(node->tag, "stream:error") == 0) {
        const char *code = wa_node_get_attr(node, "code");
        const char *ctype = wa_node_get_attr(wa_node_find_child(node, "conflict"), "type");
        if ((code && !strcmp(code, "401")) || (ctype && !strcmp(ctype, "device_removed"))) {
            int had = (sess->username != 0); session_clear();
            wa_emit_state(had ? "RESET" : "DISCONNECTED", had ? "device removed, re-pairing" : "rejected during pairing"); return had ? 1 : 2;
        }
        LOG_W("wa", "stream:error -> reconnecting with %s", WA_DB_FILE);
        return 1;
    }
    if (strcmp(node->tag, "success") == 0) { handle_success(noise, ws, node, sess); return 0; }
    const wa_node_t *pd = wa_node_find_child(node, "pair-device");
    if (pd) { wa_handle_pair_device(noise, ws, node, pd, sess); return 0; }
    if (wa_node_find_child(node, "pair-success")) { wa_handle_pair_success(noise, ws, node, sess); return 0; }
    if (strcmp(node->tag, "message") == 0) { wa_handle_incoming_message(noise, ws, node, sess); return 0; }
    if (strcmp(node->tag, "presence") == 0 || strcmp(node->tag, "chatstate") == 0) { wa_handle_presence_node(node); return 0; }
    if (strcmp(node->tag, "ack") == 0) { wa_handle_receipt_node(node); return 0; } else if (strcmp(node->tag, "call") == 0) { wa_handle_call_node(noise, ws, node); return 0; }
    if (strcmp(node->tag, "notification") == 0 || strcmp(node->tag, "receipt") == 0) {
        if (strcmp(node->tag, "receipt") == 0) wa_handle_receipt_node(node);
        if (wa_node_find_child(node, "link_code_companion_reg"))
            wa_handle_link_code_notif(noise, ws, node, sess);
        handle_stanza_ack(noise, ws, node, sess); return 0;
    }

    const char *xmlns = wa_node_get_attr(node, "xmlns"), *type = wa_node_get_attr(node, "type"), *iq_id = wa_node_get_attr(node, "id");
    if (strcmp(node->tag, "iq") == 0 && type && iq_id && (!strcmp(type, "result") || !strcmp(type, "error"))) {
        if (!strcmp(type, "error")) {
            if (strcmp(iq_id, "getkey_1") == 0) g_wa_pending.active = 0;
            else if (strcmp(iq_id, "getkey_grp") == 0) wa_group_flush_pending(noise, ws, sess, 0);
            else if (strncmp(iq_id, "gmeta_", 6) == 0) { wa_handle_group_meta_iq(node); wa_group_flush_pending(noise, ws, sess, 0); }
            return 0;
        }
        if (strncmp(iq_id, "getkey_", 7) == 0) wa_handle_getkey_result(noise, ws, node, sess);
        else if (strcmp(iq_id, "usync_1") == 0) wa_handle_usync_result(node);
        else if (strncmp(iq_id, "pp_", 3) == 0) wa_handle_pp_result(node, iq_id + 3);
        else if (strncmp(iq_id, "gmeta_", 6) == 0) { wa_handle_group_meta_iq(node); wa_group_flush_pending(noise, ws, sess, 1); }
        else if (strcmp(iq_id, "appstate_1") == 0) wa_handle_appstate_iq(node);
        else if (strcmp(iq_id, "mconn_1") == 0) wa_handle_media_conn_iq(node);
        return 0;
    }
    if (strcmp(node->tag, "iq") == 0 && xmlns && strcmp(xmlns, "urn:xmpp:ping") == 0 && type && strcmp(type, "get") == 0 && iq_id) {
        wa_node_t *pong = wa_node_new("iq"); wa_node_set_attr(pong, "to", "s.whatsapp.net");
        wa_node_set_attr(pong, "type", "result"); wa_node_set_attr(pong, "id", iq_id);
        wa_send_node(noise, ws, pong); wa_node_free(pong);
    }
    return 0;
}
