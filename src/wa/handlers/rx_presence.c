#include "wa/internal.h"
#include "config/app.h"
#include "store/store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void wa_send_presence_subscribe(noise_ctx_t *noise, ws_tls_t *ws, const char *jid) {
    if (!jid || !jid[0] || strstr(jid, "@g.us")) return;
    wa_node_t *n = wa_node_new("presence");
    if (strcmp(jid, "available") == 0 || strcmp(jid, "unavailable") == 0) {
        wa_node_set_attr(n, "type", jid);
        if (jid[0] == 'a') wa_node_set_attr(n, "name", APP_NAME);
    } else {
        static unsigned int seq = 1; char id[32];
        snprintf(id, sizeof(id), "pres_%u", seq++);
        wa_node_set_attr(n, "to", jid); wa_node_set_attr(n, "type", "subscribe"); wa_node_set_attr(n, "id", id);
    }
    wa_send_node(noise, ws, n); wa_node_free(n);
}

static void save_pres_both(const char *from, int state, int64_t last_seen) {
    store_set_presence(from, state, last_seen);
    const char *res = hist_resolve_jid(from);
    if (res && strcmp(res, from) != 0) store_set_presence(res, state, last_seen);
}

void wa_handle_presence_node(const wa_node_t *node) {
    const char *from = wa_node_get_attr(node, "from");
    if (!from || !from[0]) return;

    if (strcmp(node->tag, "presence") == 0) {
        const char *type = wa_node_get_attr(node, "type");
        const char *last = wa_node_get_attr(node, "last");
        int state = (type && strcmp(type, "unavailable") == 0)
                    ? WA_PRES_UNAVAILABLE : WA_PRES_AVAILABLE;
        int64_t last_seen = 0;
        if (last && strcmp(last, "deny") != 0) last_seen = strtoll(last, NULL, 10);
        else if (last && strcmp(last, "deny") == 0) last_seen = -1;
        save_pres_both(from, state, last_seen);
        wa_emit_refresh();
        return;
    }

    if (strcmp(node->tag, "chatstate") == 0 && node->child_count > 0 && node->children[0]) {
        const wa_node_t *ch = node->children[0];
        if (strcmp(ch->tag, "composing") == 0) {
            const char *media = wa_node_get_attr(ch, "media");
            int st = (media && strcmp(media, "audio") == 0) ? WA_PRES_RECORDING : WA_PRES_COMPOSING;
            save_pres_both(from, st, 0);
        } else if (strcmp(ch->tag, "paused") == 0) {
            save_pres_both(from, WA_PRES_AVAILABLE, 0);
        }
        wa_emit_refresh();
    }
}
