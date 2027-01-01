#ifndef WA_CLIENT_H
#define WA_CLIENT_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    void (*on_state)(const char *state, const char *detail);
    void (*on_qr)(const char *qr_payload);
    void (*on_log)(const char *line);
    void (*on_refresh)(void);
    void (*on_notify)(const char *title, const char *body);
} wa_events_t;

void wa_set_events(const wa_events_t *ev);

void wa_on_ui_send(const char *jid, const char *text);
void wa_on_ui_action(const char *jid, int act, const char *target_id, int from_me, const char *arg);
void wa_on_ui_send_media(const char *jid, const char *filepath, int is_ptt, const char *caption);
void wa_on_ui_lookup(const char *jid);
void wa_on_ui_pp(const char *jid);
void wa_on_ui_presence(const char *jid);
void wa_on_ui_read(const char *jid);
void wa_on_ui_chatstate(const char *jid, int composing);
void wa_on_ui_pair_code(const char *phone);

typedef struct {
    const char *host;
    uint16_t port;
    const char *path;
} wa_args_t;

void *wa_worker(void *arg);
void wa_request_reset(void);
void wa_updater_start(void);
void wa_group_get_members(const char *gid, char *out, size_t cap);
const char *hist_resolve_jid(const char *jid);

#endif
