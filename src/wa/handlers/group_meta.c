#include "wa/internal.h"
#include "store/store.h"
#include <stdio.h>
#include <string.h>

static wa_grp_cache_t g_grps[WA_GRP_CACHE_CAP] = {0};

wa_grp_cache_t *wa_group_find(const char *gid) {
    for (int i = 0; i < WA_GRP_CACHE_CAP; ++i) if (strcmp(g_grps[i].gid, gid) == 0) return &g_grps[i];
    for (int i = 0; i < WA_GRP_CACHE_CAP; ++i) if (!g_grps[i].gid[0]) { snprintf(g_grps[i].gid, 128, "%s", gid); return &g_grps[i]; }
    return &g_grps[0];
}

void wa_send_group_meta(noise_ctx_t *noise, ws_tls_t *ws, const char *group_jid) {
    if (!group_jid || !strstr(group_jid, "@g.us")) return;
    char id[144]; snprintf(id, sizeof(id), "gmeta_%s", group_jid);
    wa_node_t *iq = wa_node_new("iq"), *q = wa_node_new("query");
    wa_node_set_attr(iq, "to", group_jid); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "w:g2"); wa_node_set_attr(iq, "id", id);
    wa_node_set_attr(q, "request", "interactive");
    wa_node_add_child(iq, q); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

void wa_handle_group_meta_iq(const wa_node_t *node) {
    const wa_node_t *g = wa_node_find_child(node, "group");
    if (!g) {
        const char *iq_id = wa_node_get_attr(node, "id");
        if (iq_id && strncmp(iq_id, "gmeta_", 6) == 0 && iq_id[6]) {
            char nm[64]; snprintf(nm, sizeof(nm), "%s", iq_id + 6); char *at = strchr(nm, '@'); if (at) *at = '\0';
            store_upsert_contact(iq_id + 6, nm); wa_emit_refresh();
        }
        return;
    }
    const char *id = wa_node_get_attr(g, "id"), *subj = wa_node_get_attr(g, "subject");
    if (!id) return;
    char gid[128]; snprintf(gid, sizeof(gid), strchr(id, '@') ? "%s" : "%s@g.us", id);
    if (subj && subj[0]) { store_upsert_contact(gid, NULL); store_update_contact_name(gid, subj); }
    wa_grp_cache_t *gc = wa_group_find(gid);
    gc->count = 0; gc->summary[0] = '\0';
    for (size_t i = 0; i < g->child_count; ++i) {
        const wa_node_t *c = g->children[i];
        if (strcmp(c->tag, "participant") != 0) continue;
        const char *pj = wa_node_get_attr(c, "jid"), *pn = wa_node_get_attr(c, "phone_number");
        if (pj && pn && pj[0] && pn[0]) hist_lid_add(pj, pn);
        if (pj && pj[0] && gc->count < WA_GRP_MAX_MEMBERS) snprintf(gc->members[gc->count++], 96, "%s", pj);
        const char *src = (pn && pn[0]) ? pn : (pj ? hist_resolve_jid(pj) : NULL);
        if (src && src[0] && strlen(gc->summary) < 200) {
            char nm[64];
            if (store_get_contact_name(src, nm, sizeof(nm)) != 0) {
                if (strstr(src, "@lid")) continue;
                char tmp[48]; snprintf(tmp, sizeof(tmp), "%s", src);
                char *a = strchr(tmp, '@'); if (a) *a = '\0';
                size_t tl = strlen(tmp);
                if (tl >= 10 && tmp[0] == '6' && tmp[1] == '2') snprintf(nm, sizeof(nm), "+62 %.3s-%.4s-%s", tmp + 2, tmp + 5, tmp + 9);
                else snprintf(nm, sizeof(nm), "+%s", tmp);
            }
            size_t sl = strlen(gc->summary);
            snprintf(gc->summary + sl, sizeof(gc->summary) - sl, "%s%s", sl ? ", " : "", nm);
        }
    }
    wa_emit_refresh();
}

void wa_group_get_members(const char *gid, char *out, size_t cap) {
    if (!out || !cap) return;
    out[0] = '\0';
    for (int i = 0; i < WA_GRP_CACHE_CAP; ++i) if (gid && strcmp(g_grps[i].gid, gid) == 0) { snprintf(out, cap, "%s", g_grps[i].summary); return; }
}

void wa_set_group_sender(const char *target, const char *mid, const char *sender, const char *notify, int from_me) {
    if (from_me || !strstr(target, "@g.us") || (!sender[0] && (!notify || !notify[0]))) return;
    const char *rj = sender[0] ? hist_resolve_jid(sender) : ""; char num[64] = {0}, cn[64] = {0}, disp[64] = {0};
    if (rj[0] && !strstr(rj, "@lid")) { snprintf(num, sizeof(num), "%s", rj); char *c = strchr(num, ':'), *at = strchr(num, '@'); if (c && (!at || c < at)) *c = '\0'; else if (at) *at = '\0'; }
    int has_cn = (rj[0] && store_get_contact_name(rj, cn, sizeof(cn)) == 0) ||
                 (sender[0] && strcmp(sender, rj) != 0 && store_get_contact_name(sender, cn, sizeof(cn)) == 0);
    const char *pn = has_cn ? (cn[0] == '~' ? cn + 1 : NULL) : (notify && notify[0] ? (notify[0] == '~' ? notify + 1 : notify) : NULL);
    if (has_cn && cn[0] != '~') snprintf(disp, sizeof(disp), "%.63s", cn);
    else if (pn) snprintf(disp, sizeof(disp), "~ %.36s%s%.22s", pn, num[0] ? "  +" : "", num[0] ? num : "");
    else if (num[0]) snprintf(disp, sizeof(disp), "%.63s", num);
    else snprintf(disp, sizeof(disp), "%.63s", rj[0] ? rj : sender);
    store_set_msg_sender(mid, disp);
}
