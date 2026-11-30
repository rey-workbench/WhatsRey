#ifndef UI_H
#define UI_H

typedef void *(*wa_worker_fn)(void *);
typedef void (*wa_send_fn)(const char *jid, const char *text);
typedef void (*wa_media_fn)(const char *jid, const char *filepath, int is_ptt, const char *caption);
typedef void (*wa_lookup_fn)(const char *jid);

int ui_gtk_run(int argc, char **argv, wa_worker_fn worker, void *arg);
void ui_gtk_set_state(const char *state, const char *jid);
void ui_gtk_set_qr(const char *qr_payload);
void ui_gtk_log(const char *line);
void ui_gtk_set_send_cb(wa_send_fn cb);
void ui_gtk_set_media_cb(wa_media_fn cb);
void ui_gtk_set_lookup_cb(wa_lookup_fn cb);
void ui_gtk_set_pp_cb(wa_lookup_fn cb);
void ui_gtk_set_presence_cb(wa_lookup_fn cb);
void ui_gtk_refresh_chats(void);

#endif
