#include "wa/internal.h"
#include "store/store.h"
#include <stdio.h>
#include <string.h>

void wa_handle_call_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node) {
    const char *from = wa_node_get_attr(node, "from"), *id = wa_node_get_attr(node, "id");
    const wa_node_t *offer = wa_node_find_child(node, "offer");
    if (id && from) {
        wa_node_t *ack = wa_node_new("ack");
        wa_node_set_attr(ack, "id", id); wa_node_set_attr(ack, "to", from); wa_node_set_attr(ack, "class", "call");
        wa_send_node(noise, ws, ack); wa_node_free(ack);
    }
    if (!offer || !from) return;
    const char *cid = wa_node_get_attr(offer, "call-id"), *creator = wa_node_get_attr(offer, "call-creator");
    const char *rj = hist_resolve_jid(from);
    int is_vid = (wa_node_find_child(offer, "video") != NULL);
    const char *txt = is_vid ? "[Panggilan video tak terjawab]" : "[Panggilan suara tak terjawab]";
    store_upsert_contact(rj, NULL);
    store_add_message_ex(rj, cid ? cid : (id ? id : ""), 0, 0, 0, txt);
    wa_emit_notify(rj, is_vid ? "Panggilan video masuk (ditolak otomatis)" : "Panggilan suara masuk (ditolak otomatis)");
    wa_emit_refresh();
    if (cid && id) {
        wa_node_t *call = wa_node_new("call"), *rej = wa_node_new("reject");
        wa_node_set_attr(call, "to", from); wa_node_set_attr(call, "id", id);
        wa_node_set_attr(rej, "call-id", cid); wa_node_set_attr(rej, "call-creator", creator ? creator : from);
        wa_node_set_attr(rej, "count", "0"); wa_node_add_child(call, rej);
        wa_send_node(noise, ws, call); wa_node_free(call);
    }
    LOG_I("call", "rejected %s call from %s", is_vid ? "video" : "voice", rj);
}
