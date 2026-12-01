#ifndef WA_CLIENT_H
#define WA_CLIENT_H

#include "crypto/noise/noise.h"
#include "net/net.h"
#include "proto/wabinary/wabinary.h"
#include "store/session.h"

typedef struct {
    void (*on_state)(const char *state, const char *detail);
    void (*on_qr)(const char *qr_payload);
    void (*on_log)(const char *line);
    void (*on_refresh)(void);
    void (*on_notify)(const char *title, const char *body);
} wa_events_t;

void wa_set_events(const wa_events_t *ev);
void wa_emit_state(const char *state, const char *detail);
void wa_emit_qr(const char *qr_payload);
void wa_emit_refresh(void);
void wa_emit_notify(const char *title, const char *body);

typedef struct {
    int active;
    int is_media;
    int is_ptt;
    char jid[160];
    char text[1024];
    char filepath[512];
    char resend_id[64];
} wa_pending_t;

extern wa_pending_t g_wa_pending;

uint32_t wa_rand_u32(void);
void wa_send_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node);
wa_node_t *wa_make_bin_node(const char *tag, const uint8_t *data, size_t len);
void wa_upload_prekeys(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess);
void wa_send_encrypted_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                            const char *to_jid, wa_signal_session_t *sig, const char *text);

void wa_on_ui_send(const char *jid, const char *text);
void wa_on_ui_action(const char *jid, int act, const char *target_id, int from_me, const char *arg);
void wa_on_ui_send_media(const char *jid, const char *filepath, int is_ptt, const char *caption);
void wa_on_ui_lookup(const char *jid);
void wa_on_ui_pp(const char *jid);
void wa_on_ui_presence(const char *jid);
void wa_on_ui_read(const char *jid);
void wa_on_ui_chatstate(const char *jid, int composing);
void wa_on_ui_pair_code(const char *phone);
void wa_send_ping(noise_ctx_t *noise, ws_tls_t *ws);
void wa_process_outbox(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess);
int wa_handle_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, wa_session_t *sess);
void wa_process_history_sync(const wa_history_notif_t *notif);
int wa_handle_appstate_msg(const uint8_t *buf, size_t len);
void wa_request_appstate_sync(noise_ctx_t *noise, ws_tls_t *ws);
void wa_handle_appstate_iq(const wa_node_t *node);

typedef struct {
    const char *host;
    uint16_t port;
    const char *path;
} wa_args_t;

void *wa_worker(void *arg);
int wa_run_event_loop(noise_ctx_t *noise, ws_tls_t *ws, wa_session_t *sess);
void wa_request_reset(void);
void wa_updater_start(void);
void wa_group_get_members(const char *gid, char *out, size_t cap);
const char *hist_resolve_jid(const char *jid);

#endif
