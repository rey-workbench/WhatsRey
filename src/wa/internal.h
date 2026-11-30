#ifndef WA_INTERNAL_H
#define WA_INTERNAL_H

#include "wa.h"

void wa_handle_pair_device(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                           const wa_node_t *pd, const wa_session_t *sess);
void wa_handle_pair_success(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                            wa_session_t *sess);
void wa_handle_getkey_result(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                             const wa_session_t *sess);
void wa_handle_usync_result(const wa_node_t *node);
void wa_handle_pp_result(const wa_node_t *node, const char *target_jid);
void wa_handle_presence_node(const wa_node_t *node);
void wa_handle_receipt_node(const wa_node_t *node);
void wa_send_presence_subscribe(noise_ctx_t *noise, ws_tls_t *ws, const char *jid);
void wa_handle_incoming_message(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                                const wa_session_t *sess);

void hist_lid_add(const char *lid, const char *pn);
const char *hist_resolve_jid(const char *jid);
int hist_is_ignored(const char *jid);
void hist_parse_lid_mapping(const uint8_t *buf, size_t len);
void hist_parse_pushname(const uint8_t *buf, size_t len);
void hist_parse_conversation(const uint8_t *buf, size_t len);

int as_read_inner(const uint8_t *buf, size_t len, uint32_t field,
                  const uint8_t **out, size_t *out_len);
const uint8_t *as_find_key(const uint8_t *id, size_t id_len);

#endif
