#include "wa/internal.h"

#include "store/store.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct { char id[64], jid[128], text[1024]; } g_last_tx = {0};

void wa_note_tx(const char *id, const char *jid, const char *text) {
    snprintf(g_last_tx.id, sizeof(g_last_tx.id), "%s", id);
    snprintf(g_last_tx.jid, sizeof(g_last_tx.jid), "%s", jid);
    snprintf(g_last_tx.text, sizeof(g_last_tx.text), "%s", text);
}

static void handle_retry_receipt(const wa_node_t *node) {
    const char *from = wa_node_get_attr(node, "from"), *part = wa_node_get_attr(node, "participant"), *id = wa_node_get_attr(node, "id");
    if (!from) return;
    const char *tgt = (part && part[0]) ? part : from;
    session_del_sig(tgt);
    const char *rj = hist_resolve_jid(tgt);
    if (rj && strcmp(rj, tgt) != 0) session_del_sig(rj);
    const wa_node_t *rt = wa_node_find_child(node, "retry");
    const char *cs = rt ? wa_node_get_attr(rt, "count") : NULL;
    int cnt = cs ? atoi(cs) : 1;
    if (id && g_last_tx.id[0] && strcmp(id, g_last_tx.id) == 0 && cnt <= 2) {
        session_del_sig(g_last_tx.jid);
        LOG_I("retry", "reset sig & resending to %s", g_last_tx.jid);
        wa_on_ui_action(g_last_tx.jid, -1, g_last_tx.id, 0, g_last_tx.text);
        g_last_tx.id[0] = '\0';
    }
}

/* Mirrors WhiskeySockets/Baileys getStatusFromReceiptType + handleReceipt */
static int status_from_receipt_type(const char *type) {
    if (!type || !type[0] || strcmp(type, "delivery") == 0) return WA_STATUS_DELIVERY_ACK;
    if (strcmp(type, "read") == 0 || strcmp(type, "read-self") == 0) return WA_STATUS_READ;
    if (strcmp(type, "played") == 0) return WA_STATUS_PLAYED;
    if (strcmp(type, "sender") == 0 || strcmp(type, "retry") == 0) return WA_STATUS_SERVER_ACK;
    return 0;
}

void wa_handle_receipt_node(const wa_node_t *node) {
    if (!node) return;
    int status = 0;
    if (strcmp(node->tag, "ack") == 0) {
        const char *cls = wa_node_get_attr(node, "class");
        if (!cls || strcmp(cls, "message") != 0) return;
        status = WA_STATUS_SERVER_ACK;
    } else if (strcmp(node->tag, "receipt") == 0) {
        const char *from = wa_node_get_attr(node, "from");
        if (from && strchr(from, ':')) {
            char base[128]; snprintf(base, sizeof(base), "%s", from);
            char *c = strchr(base, ':'), *a = strchr(base, '@');
            if (c && a && c < a) { memmove(c, a, strlen(a) + 1); wa_md_add_device(hist_resolve_jid(base), from); }
        }
        const char *rt = wa_node_get_attr(node, "type");
        if (rt && strcmp(rt, "retry") == 0) handle_retry_receipt(node);
        status = status_from_receipt_type(rt);
    }
    if (status <= 0) return;

    int changed = 0;
    const char *id = wa_node_get_attr(node, "id");
    if (id && id[0]) changed |= store_update_msg_status(id, status);

    const wa_node_t *lst = wa_node_find_child(node, "list");
    if (lst) {
        store_begin_batch();
        for (size_t i = 0; i < lst->child_count; ++i) {
            const char *iid = wa_node_get_attr(lst->children[i], "id");
            if (iid && iid[0]) changed |= store_update_msg_status(iid, status);
        }
        store_end_batch();
    }
    if (changed) wa_emit_refresh();
}
