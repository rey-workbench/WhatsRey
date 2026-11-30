#ifndef WA_CLIENT_H
#define WA_CLIENT_H

#include "crypto/noise.h"
#include "net/ws_tls.h"
#include "proto/wabinary.h"
#include "store/session.h"

typedef struct {
    int active;
    char jid[160];
    char text[1024];
} wa_pending_t;

extern wa_pending_t g_wa_pending;

void wa_send_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node);
wa_node_t *wa_make_bin_node(const char *tag, const uint8_t *data, size_t len);
void wa_upload_prekeys(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess);
void wa_send_encrypted_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                            const char *to_jid, wa_signal_session_t *sig, const char *text);

void wa_on_ui_send(const char *jid, const char *text);
void wa_on_ui_lookup(const char *jid);
void wa_send_ping(noise_ctx_t *noise, ws_tls_t *ws);
void wa_process_outbox(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess);
int wa_handle_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, wa_session_t *sess);

#endif
