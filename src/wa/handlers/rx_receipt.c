#include "wa/internal.h"

#include "store/store.h"

#include <string.h>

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
        status = status_from_receipt_type(wa_node_get_attr(node, "type"));
    }
    if (status <= 0) return;

    int changed = 0;
    const char *id = wa_node_get_attr(node, "id");
    if (id && id[0]) changed |= store_update_msg_status(id, status);

    const wa_node_t *lst = wa_node_find_child(node, "list");
    if (lst) {
        for (size_t i = 0; i < lst->child_count; ++i) {
            const char *iid = wa_node_get_attr(lst->children[i], "id");
            if (iid && iid[0]) changed |= store_update_msg_status(iid, status);
        }
    }
    if (changed) wa_emit_refresh();
}
