#include "wa/internal.h"

#include "store/store.h"

#include <stdio.h>
#include <string.h>

static uint32_t read_be_u(const uint8_t *p, size_t len) {
    uint32_t v = 0;
    for (size_t i = 0; i < len && i < 4; ++i) v = (v << 8) | p[i];
    return v;
}

static int init_sig_user(const wa_node_t *usr, const wa_session_t *sess, wa_signal_session_t *sig) {
    const wa_node_t *reg_n = wa_node_find_child(usr, "registration"), *id_n = wa_node_find_child(usr, "identity");
    const wa_node_t *skey_n = wa_node_find_child(usr, "skey"), *key_n = wa_node_find_child(usr, "key");
    const wa_node_t *sid_n = wa_node_find_child(skey_n, "id"), *sval_n = wa_node_find_child(skey_n, "value");
    if (!reg_n || !id_n || id_n->content_len < 32 || !sid_n || !sval_n || sval_n->content_len < 32) return -1;
    int has_pk = 0; uint32_t r_pkid = 0; uint8_t r_pkpub[32] = {0};
    if (key_n) {
        const wa_node_t *kid_n = wa_node_find_child(key_n, "id"), *kval_n = wa_node_find_child(key_n, "value");
        if (kid_n && kval_n && kval_n->content_len >= 32) { has_pk = 1; r_pkid = read_be_u(kid_n->content, kid_n->content_len); memcpy(r_pkpub, kval_n->content, 32); }
    }
    return signal_init_outbound(sig, &sess->ident_kp, read_be_u(reg_n->content, reg_n->content_len),
                                id_n->content, read_be_u(sid_n->content, sid_n->content_len),
                                sval_n->content, has_pk, r_pkid, r_pkpub);
}

void wa_handle_getkey_result(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                             const wa_session_t *sess) {
    const char *iq_id = wa_node_get_attr(node, "id");
    int is_self = (iq_id && strcmp(iq_id, "getkey_self") == 0);
    int is_grp = (iq_id && strcmp(iq_id, "getkey_grp") == 0);
    if (!is_self && !is_grp && !g_wa_pending.active) return;
    const wa_node_t *lst = wa_node_find_child(node, "list");
    if (!lst) { if (!is_self && !is_grp) g_wa_pending.active = 0; return; }
    if (is_self || is_grp) {
        for (size_t i = 0; i < lst->child_count; ++i) {
            const wa_node_t *u = lst->children[i]; wa_signal_session_t sig;
            if (!u || strcmp(u->tag, "user") != 0) continue;
            const char *uj = wa_node_get_attr(u, "jid");
            if (uj && init_sig_user(u, sess, &sig) == 0) session_save_sig(uj, &sig);
        }
        if (is_grp) wa_group_flush_pending(noise, ws, sess, 0);
        return;
    }
    const wa_node_t *usr = wa_node_find_child(lst, "user"); wa_signal_session_t sig;
    if (usr && init_sig_user(usr, sess, &sig) == 0) {
        if (g_wa_pending.is_media)
            wa_send_media_file(noise, ws, sess, g_wa_pending.jid, &sig, g_wa_pending.filepath, g_wa_pending.is_ptt, g_wa_pending.text);
        else if (g_wa_pending.resend_id[0]) wa_resend_encrypted_text(noise, ws, sess, g_wa_pending.jid, &sig, g_wa_pending.resend_id, g_wa_pending.text);
        else wa_send_encrypted_text(noise, ws, sess, g_wa_pending.jid, &sig, g_wa_pending.text);
    } else LOG_E("signal", "init_outbound failed");
    g_wa_pending.active = 0;
}

void wa_handle_usync_result(const wa_node_t *node) {
    const wa_node_t *lst = wa_node_find_child(wa_node_find_child(node, "usync"), "list");
    if (!lst) return;
    for (size_t i = 0; i < lst->child_count; ++i) {
        const wa_node_t *u = lst->children[i];
        const char *jid = wa_node_get_attr(u, "jid");
        if (!jid) continue;
        const wa_node_t *vn = wa_node_find_child(wa_node_find_child(u, "business"), "verified_name");
        const char *name = wa_node_get_attr(vn, "name");
        const char *lid = wa_node_get_attr(wa_node_find_child(u, "lid"), "val");
        if (lid && lid[0] && strstr(jid, "@s.whatsapp.net")) { hist_lid_add(lid, jid); store_merge_jid(lid, jid); }
        if (name && name[0]) {
            store_update_contact_name(jid, name);
            if (lid) store_update_contact_name(lid, name);
        } else if (lid && strstr(jid, "@s.whatsapp.net")) {
            char pn[64]; snprintf(pn, sizeof(pn), "%s", jid);
            char *at = strchr(pn, '@'); if (at) *at = '\0';
            store_upsert_contact(lid, pn);
        }
        const wa_node_t *dl = wa_node_find_child(wa_node_find_child(u, "devices"), "device-list");
        if (dl && strstr(jid, "@")) {
            char devs[8][96]; size_t dn = 0;
            const char *base = (lid && lid[0]) ? lid : hist_pn_to_lid(jid);
            if (!base) base = jid;
            char user[64]; snprintf(user, sizeof(user), "%s", base);
            char *at = strchr(user, '@'); const char *dom = at ? at + 1 : "s.whatsapp.net";
            if (at) *at = '\0';
            for (size_t k = 0; k < dl->child_count && dn < 8; ++k) {
                const char *did = wa_node_get_attr(dl->children[k], "id");
                if (did && strcmp(did, "0") != 0)
                    snprintf(devs[dn++], 96, "%s:%s@%s", user, did, dom);
            }
            if (dn > 0) wa_md_set_devices(jid, devs, dn);
        }
    }
    wa_emit_refresh();
}
