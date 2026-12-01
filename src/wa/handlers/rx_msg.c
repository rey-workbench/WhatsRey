#include "wa/internal.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void notify_in(const char *target, const char *notify, const char *body) {
    store_upsert_contact(target, NULL);
    if (!strstr(target, "@g.us")) wa_upsert_pushname(target, notify);
    store_inc_unread(target, 1);
    char dn[128]; if (store_get_contact_name(target, dn, sizeof(dn)) != 0) snprintf(dn, sizeof(dn), "%s", notify && notify[0] ? notify : target);
    wa_emit_notify(dn, body);
}
void wa_set_group_sender(const char *target, const char *mid, const char *sender, const char *notify, int from_me) {
    if (from_me || !strstr(target, "@g.us") || (!sender[0] && (!notify || !notify[0]))) return;
    const char *rj = sender[0] ? hist_resolve_jid(sender) : ""; char num[64] = {0}, cn[64] = {0}, disp[64] = {0};
    if (rj[0]) { snprintf(num, sizeof(num), "%s", rj); char *c = strchr(num, ':'), *at = strchr(num, '@'); if (c && (!at || c < at)) *c = '\0'; else if (at) *at = '\0'; }
    int has_cn = (rj[0] && store_get_contact_name(rj, cn, sizeof(cn)) == 0);
    const char *pn = has_cn ? (cn[0] == '~' ? cn + 1 : NULL) : (notify && notify[0] ? (notify[0] == '~' ? notify + 1 : notify) : NULL);
    if (has_cn && cn[0] != '~') snprintf(disp, sizeof(disp), "%.63s", cn);
    else if (pn) snprintf(disp, sizeof(disp), "~ %.36s%s%.22s", pn, num[0] ? "  +" : "", num[0] ? num : "");
    else snprintf(disp, sizeof(disp), "%.63s", num);
    store_set_msg_sender(mid, disp);
}
static void handle_decrypted(noise_ctx_t *noise, ws_tls_t *ws, const char *chat_jid, const char *msg_id,
                             const char *sender, const char *notify, int64_t ts, const uint8_t *pt, size_t pt_len) {
    char text[512], dest_jid[128] = {0}, tid[96] = {0}, act_arg[256] = {0}; int act = 0; wa_media_desc_t md;
    int from_me = (signal_extract_device_sent_jid(pt, pt_len, dest_jid, sizeof(dest_jid)) == 0);
    const char *target = from_me ? hist_resolve_jid(dest_jid) : chat_jid;
    if (signal_extract_msg_action(pt, pt_len, &act, tid, sizeof(tid), act_arg, sizeof(act_arg)) == 0 && act >= 2) {
        if (act == 2) store_set_msg_reaction(tid, act_arg); else store_edit_msg(tid, act == 3 ? act_arg : "[Pesan dihapus]");
        wa_emit_refresh();
    } else if (signal_extract_media_msg(pt, pt_len, &md) == 0) {
        static const char *LBL[] = {"[Gambar]", "[Dokumen]", "[Audio]", "[Voice Note]", "[Video]"};
        char prev[512]; int t = (md.type >= 0 && md.type <= 4) ? md.type : 1;
        if (t == WA_MEDIA_DOCUMENT && md.filename[0]) snprintf(prev, sizeof(prev), "[Dokumen] %s", md.filename);
        else if (md.caption[0]) snprintf(prev, sizeof(prev), "%s %s", LBL[t], md.caption); else snprintf(prev, sizeof(prev), "%s", LBL[t]);
        if (!from_me) notify_in(target, notify, prev);
        store_add_message_ex(target, msg_id, from_me, ts, from_me ? WA_STATUS_SERVER_ACK : 0, prev);
        wa_set_group_sender(target, msg_id, sender, notify, from_me); wa_download_media_async(msg_id, &md); wa_emit_refresh();
    } else if (signal_decode_text_msg(pt, pt_len, text, sizeof(text)) == 0) {
        if (!from_me) notify_in(target, notify, text);
        store_add_message_ex(target, msg_id, from_me, ts, from_me ? WA_STATUS_SERVER_ACK : 0, text);
        wa_set_group_sender(target, msg_id, sender, notify, from_me);
        if (act == 1) store_set_msg_extra(msg_id, NULL, act_arg[0] ? act_arg : "Pesan dibalas");
        wa_emit_refresh();
    } else {
        wa_history_notif_t hn;
        if (signal_extract_history_notif(pt, pt_len, &hn) == 0) wa_process_history_sync(&hn);
        else if (wa_handle_appstate_msg(pt, pt_len) == 0) wa_request_appstate_sync(noise, ws);
    }
}

void wa_handle_incoming_message(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                                const wa_session_t *sess) {
    const char *from = wa_node_get_attr(node, "from"), *msg_id = wa_node_get_attr(node, "id");
    const char *part = wa_node_get_attr(node, "participant"), *notify = wa_node_get_attr(node, "notify");
    const char *ts_str = wa_node_get_attr(node, "t"), *sender_pn = wa_node_get_attr(node, "sender_pn"), *part_pn = wa_node_get_attr(node, "participant_pn"), *sender = part ? part : from;
    if (!from || !msg_id || !sender || strstr(from, "status@broadcast") || strstr(from, "@newsletter")) return;
    int64_t ts = ts_str ? atoll(ts_str) : 0;
    const char *chat_jid = (sender_pn && sender_pn[0] && !part) ? sender_pn : from;
    if (sender_pn && sender_pn[0] && !part && strcmp(from, sender_pn) != 0) hist_lid_add(from, sender_pn);
    if (part && part_pn && part_pn[0]) hist_lid_add(part, part_pn);
    int any_ok = 0;
    for (size_t i = 0; i < node->child_count; ++i) {
        const wa_node_t *enc = node->children[i];
        if (!enc || strcmp(enc->tag, "enc") != 0 || !enc->content || !enc->content_len) continue;
        const char *etype = wa_node_get_attr(enc, "type"); if (!etype) continue;
        wa_signal_session_t sig = {0}; wa_sender_key_t sk = {0};
        uint8_t *pt = NULL; size_t pt_len = 0; int rc = -1, is_sk = 0; const char *sig_key = sender;
        if (strcmp(etype, "pkmsg") == 0)
            rc = signal_decrypt_pkmsg(&sig, &sess->ident_kp, &sess->skey_kp, g_prekeys.keys, WA_PREKEY_COUNT, enc->content, enc->content_len, &pt, &pt_len);
        else if (strcmp(etype, "msg") == 0) {
            const char *alt = (sender_pn && sender_pn[0]) ? sender_pn : hist_resolve_jid(sender);
            if (session_load_sig(sender, &sig) != 0 && alt[0] && strcmp(alt, sender) != 0 && session_load_sig(alt, &sig) == 0) sig_key = alt;
            if (sig.has_recv_ratchet || sig.send_n > 0 || sig.recv_n > 0 || sig.pending_pkmsg)
                rc = signal_decrypt_msg(&sig, &sess->ident_kp, enc->content, enc->content_len, &pt, &pt_len);
        } else if (strcmp(etype, "skmsg") == 0 && session_load_sk(from, sender, &sk) == 0) { rc = signal_sk_decrypt(&sk, enc->content, enc->content_len, &pt, &pt_len); is_sk = 1; }
        if (rc == 0) {
            any_ok = 1;
            if (is_sk) session_save_sk(from, sender, &sk);
            else { session_save_sig(sig_key, &sig); if (sender_pn && sender_pn[0] && strcmp(sig_key, sender_pn) != 0) session_save_sig(sender_pn, &sig); }
            char sk_gid[128];
            if (!is_sk && signal_sk_parse_dist(pt, pt_len, sk_gid, sizeof(sk_gid), &sk) == 0) session_save_sk(sk_gid, sender, &sk);
            handle_decrypted(noise, ws, chat_jid, msg_id, (sender_pn && sender_pn[0]) ? sender_pn : sender, notify, ts, pt, pt_len);
            free(pt);
        } else { LOG_W("rx", "decrypt failed (from=%s, type=%s)", sender, etype); if (strcmp(etype, "msg") == 0) session_del_sig(sig_key); }
    }
    wa_node_t *rcpt = wa_node_new("receipt");
    wa_node_set_attr(rcpt, "to", from); wa_node_set_attr(rcpt, "id", msg_id);
    wa_node_set_attr(rcpt, "type", any_ok ? "delivery" : "retry");
    if (part) wa_node_set_attr(rcpt, "participant", part);
    if (!any_ok) {
        wa_node_t *rt = wa_node_new("retry");
        wa_node_set_attr(rt, "count", "1"); wa_node_set_attr(rt, "id", msg_id); wa_node_set_attr(rt, "v", "1");
        if (ts_str) wa_node_set_attr(rt, "t", ts_str);
        uint8_t rbe[4] = {(uint8_t)(sess->reg_id >> 24), (uint8_t)(sess->reg_id >> 16), (uint8_t)(sess->reg_id >> 8), (uint8_t)sess->reg_id};
        wa_node_add_child(rcpt, rt); wa_node_add_child(rcpt, wa_make_bin_node("registration", rbe, 4));
    }
    wa_send_node(noise, ws, rcpt); wa_node_free(rcpt);
}
