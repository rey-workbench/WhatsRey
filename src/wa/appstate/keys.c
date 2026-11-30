#include "wa/internal.h"

#include "proto/protobuf/pb.h"

#include <string.h>

void as_save_keys(void);
size_t as_key_count(void);
int as_put_key(const uint8_t *id, size_t id_len, const uint8_t data[32]);

int as_read_inner(const uint8_t *buf, size_t len, uint32_t target_field,
                  const uint8_t **out, size_t *out_len) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            if (field == target_field) { *out = buf + pos; *out_len = (size_t)blen; return 0; }
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
    }
    return -1;
}

int wa_handle_appstate_msg(const uint8_t *buf, size_t len) {
    if (!buf || len == 0) return -1;
    uint8_t pad = buf[len - 1];
    size_t unpadded = (pad >= 1 && pad <= 16 && pad <= len) ? (len - pad) : len;
    const uint8_t *pmsg = NULL, *ks = NULL;
    size_t pmsg_len = 0, ks_len = 0, pos = 0;
    if (as_read_inner(buf, unpadded, 12, &pmsg, &pmsg_len) != 0 ||
        as_read_inner(pmsg, pmsg_len, 7, &ks, &ks_len) != 0) return -1;
    int added = 0;
    while (pos < ks_len) {
        uint64_t tag = 0;
        if (pb_read_varint(ks, ks_len, &pos, &tag) != 0) break;
        if ((tag & 7) == 2 && (tag >> 3) == 1) {
            uint64_t blen = 0;
            if (pb_read_varint(ks, ks_len, &pos, &blen) != 0 || pos + blen > ks_len) break;
            const uint8_t *kw = NULL, *dw = NULL, *id = NULL, *data = NULL;
            size_t kwl = 0, dwl = 0, idl = 0, dl = 0;
            if (as_read_inner(ks + pos, (size_t)blen, 1, &kw, &kwl) == 0 &&
                as_read_inner(ks + pos, (size_t)blen, 2, &dw, &dwl) == 0 &&
                as_read_inner(kw, kwl, 1, &id, &idl) == 0 && idl > 0 && idl <= 16 &&
                as_read_inner(dw, dwl, 1, &data, &dl) == 0 && dl == 32)
                added += as_put_key(id, idl, data);
            pos += (size_t)blen;
        } else if (pb_skip_field(ks, ks_len, &pos, (uint8_t)(tag & 7)) != 0) break;
    }
    if (added > 0) as_save_keys();
    return added > 0 ? 0 : -1;
}

void wa_request_appstate_sync(noise_ctx_t *noise, ws_tls_t *ws) {
    if (as_key_count() == 0) return;
    wa_node_t *iq = wa_node_new("iq"), *sync = wa_node_new("sync"), *col = wa_node_new("collection");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "w:sync:app:state"); wa_node_set_attr(iq, "id", "appstate_1");
    wa_node_set_attr(col, "name", "critical_unblock_low");
    wa_node_set_attr(col, "version", "0"); wa_node_set_attr(col, "return_snapshot", "true");
    wa_node_add_child(sync, col); wa_node_add_child(iq, sync);
    wa_send_node(noise, ws, iq); wa_node_free(iq);
}
