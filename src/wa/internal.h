#ifndef WA_INTERNAL_H
#define WA_INTERNAL_H

#include "wa.h"
#include "config/app.h"
#include "config/log.h"
#include "crypto/noise/noise.h"
#include "net/net.h"
#include "proto/wabinary/wabinary.h"
#include "store/session.h"

void wa_emit_state(const char *state, const char *detail); void wa_emit_qr(const char *qr_payload);
void wa_emit_refresh(void); void wa_emit_notify(const char *title, const char *body);
typedef struct { int active, is_media, is_ptt; char jid[160], text[1024], filepath[512], resend_id[64]; } wa_pending_t;
extern wa_pending_t g_wa_pending;
uint32_t wa_rand_u32(void);
void wa_send_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node);
wa_node_t *wa_make_bin_node(const char *tag, const uint8_t *data, size_t len);
void wa_upload_prekeys(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess);
void wa_send_encrypted_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *to_jid, wa_signal_session_t *sig, const char *text);
void wa_send_ping(noise_ctx_t *noise, ws_tls_t *ws);
void wa_process_outbox(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess);
int wa_handle_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, wa_session_t *sess);
void wa_process_history_sync(const wa_history_notif_t *notif);
int wa_handle_appstate_msg(const uint8_t *buf, size_t len);
void wa_request_appstate_sync(noise_ctx_t *noise, ws_tls_t *ws);
void wa_handle_appstate_iq(const wa_node_t *node);
int wa_run_event_loop(noise_ctx_t *noise, ws_tls_t *ws, wa_session_t *sess);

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
void wa_handle_call_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node); void wa_send_status_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *text);
void wa_send_community_subgroups(noise_ctx_t *noise, ws_tls_t *ws, const char *gid); void wa_send_newsletter_follow(noise_ctx_t *noise, ws_tls_t *ws, const char *jid, int follow);
void wa_note_tx(const char *id, const char *jid, const char *text); void wa_resend_encrypted_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *to_jid, wa_signal_session_t *sig, const char *msg_id, const char *text);
void wa_send_presence_subscribe(noise_ctx_t *noise, ws_tls_t *ws, const char *jid);
void wa_send_read_receipts(noise_ctx_t *noise, ws_tls_t *ws, const char *jid);
void wa_send_chatstate(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *jid, int composing);
void wa_send_usync(noise_ctx_t *noise, ws_tls_t *ws, const char *jid);
void wa_send_pp_req(noise_ctx_t *noise, ws_tls_t *ws, const char *jid);
void wa_request_media_conn(noise_ctx_t *noise, ws_tls_t *ws);
void wa_handle_media_conn_iq(const wa_node_t *node);
int wa_media_upload(wa_media_type_t type, const wa_media_enc_t *enc,
                    char *url_out, size_t ucap, char *dp_out, size_t dcap);
void wa_send_media_file(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                        const char *to_jid, wa_signal_session_t *sig,
                        const char *filepath, int force_ptt, const char *caption);
void wa_download_media_async(const char *msg_id, const wa_media_desc_t *desc);
void wa_send_encrypted_action(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                              const char *to_jid, wa_signal_session_t *sig, int act,
                              const char *target_id, int from_me, const char *arg);
void wa_md_set_devices(const char *jid, const char devs[][96], size_t n); void wa_md_add_device(const char *jid, const char *dev);
wa_node_t *wa_make_enc_to_node(const char *jid, const uint8_t *ct, size_t len, int is_pkmsg);
size_t wa_md_get_devices(const char *jid, char out[][96], size_t max_n);
void wa_md_append_fanout(wa_node_t *parts, const wa_session_t *sess, const char *to_jid,
                         const uint8_t *pt, size_t pt_len);
void wa_md_ensure_self(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *lid_attr);
void wa_md_fetch_devs(noise_ctx_t *noise, ws_tls_t *ws, const char *to_jid);
void wa_request_pairing_code(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *phone);
void wa_handle_link_code_notif(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, wa_session_t *sess);
void wa_prefetch_start(void);
int wa_prefetch_tick(noise_ctx_t *noise, ws_tls_t *ws);
void wa_wake_loop(void);
int wa_prefetch_pending(void);
#define WA_GRP_CACHE_CAP 16
#define WA_GRP_MAX_MEMBERS 256
typedef struct { char gid[128]; char members[WA_GRP_MAX_MEMBERS][96]; size_t count; char summary[256]; } wa_grp_cache_t;
wa_grp_cache_t *wa_group_find(const char *gid);
void wa_send_group_meta(noise_ctx_t *noise, ws_tls_t *ws, const char *group_jid);
void wa_handle_group_meta_iq(const wa_node_t *node);
void wa_send_group_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *group_jid, const char *text); void wa_send_group_action(noise_ctx_t *n, ws_tls_t *w, const wa_session_t *s, const char *g, int act, const char *tid, int fme, const char *arg);
void wa_send_block(noise_ctx_t *n, ws_tls_t *w, const char *jid, int block); void wa_send_ephemeral(noise_ctx_t *n, ws_tls_t *w, const char *jid, uint32_t exp_sec); void wa_send_appstate_patch(noise_ctx_t *n, ws_tls_t *w, int kind, const char *jid, const char *mid, int fme, int on); void wa_handle_chat_ctl(noise_ctx_t *n, ws_tls_t *w, const char *jid, int act, const char *tid, int fme, const char *arg);
void wa_group_flush_pending(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, int fetch_missing);
void wa_handle_incoming_message(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                                const wa_session_t *sess);
void wa_set_group_sender(const char *target, const char *mid, const char *sender, const char *notify, int from_me);

void hist_lid_add(const char *lid, const char *pn);
void wa_upsert_pushname(const char *jid, const char *name);
const char *hist_resolve_jid(const char *jid);
const char *hist_pn_to_lid(const char *pn);
int hist_is_ignored(const char *jid);
void hist_parse_lid_mapping(const uint8_t *buf, size_t len);
void hist_parse_pushname(const uint8_t *buf, size_t len);
void hist_parse_conversation(const uint8_t *buf, size_t len);
void wa_send_history_ondemand(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                              const char *chat_jid, const char *oldest_id, int oldest_from_me, int64_t oldest_ts);

int as_read_inner(const uint8_t *buf, size_t len, uint32_t field,
                  const uint8_t **out, size_t *out_len);
const uint8_t *as_find_key(const uint8_t *id, size_t id_len); const uint8_t *as_latest_key(const uint8_t **id_out, size_t *id_len_out);

#endif
