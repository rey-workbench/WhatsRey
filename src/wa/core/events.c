#include "wa/wa.h"
#include "config/log.h"

#include <openssl/rand.h>
#include <stdlib.h>
#include <string.h>

static wa_events_t g_events = {0};
wa_pending_t g_wa_pending = {0};

void wa_set_events(const wa_events_t *ev) {
    if (ev) { g_events = *ev; wa_log_set_sink(ev->on_log); }
}

void wa_emit_state(const char *state, const char *detail) {
    if (g_events.on_state) g_events.on_state(state, detail);
}

void wa_emit_qr(const char *qr_payload) {
    if (g_events.on_qr) g_events.on_qr(qr_payload);
}

void wa_emit_log(const char *line) {
    if (g_events.on_log) g_events.on_log(line);
}

void wa_emit_refresh(void) {
    if (g_events.on_refresh) g_events.on_refresh();
}

void wa_emit_notify(const char *title, const char *body) {
    if (g_events.on_notify) g_events.on_notify(title, body);
}

uint32_t wa_rand_u32(void) {
    uint32_t v = 0;
    RAND_bytes((unsigned char *)&v, sizeof(v));
    return v;
}

void wa_send_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node) {
    uint8_t *enc = NULL;
    size_t elen = 0;
    if (wa_node_encode(node, &enc, &elen) == 0) {
        noise_send(noise, ws, enc, elen);
        free(enc);
    }
}

wa_node_t *wa_make_bin_node(const char *tag, const uint8_t *data, size_t len) {
    wa_node_t *n = wa_node_new(tag);
    if (!n) return NULL;
    n->content = malloc(len ? len : 1);
    if (!n->content) { wa_node_free(n); return NULL; }
    if (len > 0) memcpy(n->content, data, len);
    n->content_len = len;
    return n;
}

wa_node_t *wa_make_enc_to_node(const char *jid, const uint8_t *ct, size_t len, int is_pkmsg) {
    wa_node_t *to_n = wa_node_new("to"), *enc = wa_make_bin_node("enc", ct, len);
    wa_node_set_attr(to_n, "jid", jid);
    wa_node_set_attr(enc, "v", "2");
    wa_node_set_attr(enc, "type", is_pkmsg ? "pkmsg" : "msg");
    wa_node_add_child(to_n, enc);
    return to_n;
}

void wa_send_ping(noise_ctx_t *noise, ws_tls_t *ws) {
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net");
    wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "w:p");
    wa_node_set_attr(iq, "id", "ping_1");
    wa_node_add_child(iq, wa_node_new("ping"));
    wa_send_node(noise, ws, iq);
    wa_node_free(iq);
}
