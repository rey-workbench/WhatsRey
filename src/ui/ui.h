#ifndef UI_H
#define UI_H

#include <stddef.h>

typedef void *(*wa_worker_fn)(void *);
typedef void (*wa_send_fn)(const char *jid, const char *text);
typedef void (*wa_media_fn)(const char *jid, const char *filepath, int is_ptt, const char *caption);
typedef void (*wa_lookup_fn)(const char *jid);
typedef void (*wa_chatstate_fn)(const char *jid, int composing);
typedef void (*wa_action_fn)(const char *jid, int act, const char *target_id, int from_me, const char *arg);
typedef void (*wa_reset_fn)(void);
typedef const char *(*wa_resolve_jid_fn)(const char *jid);
typedef void (*wa_group_members_fn)(const char *gid, char *out, size_t cap);

int ui_gtk_run(int argc, char **argv, wa_worker_fn worker, void *arg);
void ui_gtk_set_state(const char *state, const char *jid);
void ui_gtk_set_qr(const char *qr_payload);
void ui_gtk_log(const char *line);
void ui_gtk_set_send_cb(wa_send_fn cb);
void ui_gtk_set_media_cb(wa_media_fn cb);
void ui_gtk_set_lookup_cb(wa_lookup_fn cb);
void ui_gtk_set_pp_cb(wa_lookup_fn cb);
void ui_gtk_set_presence_cb(wa_lookup_fn cb);
void ui_gtk_set_read_cb(wa_lookup_fn cb);
void ui_gtk_set_chatstate_cb(wa_chatstate_fn cb);
void ui_gtk_set_action_cb(wa_action_fn cb);
void ui_gtk_set_pair_code_cb(wa_lookup_fn cb);
void ui_gtk_set_reset_cb(wa_reset_fn cb);
void ui_gtk_set_resolve_jid_cb(wa_resolve_jid_fn cb);
void ui_gtk_set_group_members_cb(wa_group_members_fn cb);
void ui_gtk_refresh_chats(void);
void ui_gtk_notify(const char *title, const char *body);

#endif
