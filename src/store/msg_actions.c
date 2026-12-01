#include "internal.h"

#include <stdio.h>
#include <string.h>

static wa_chat_msg_t *find_msg_locked(const char *msg_id) {
    for (size_t i = g_msg_count; i > 0; --i) {
        if (g_msgs[i - 1].id[0] && strcmp(g_msgs[i - 1].id, msg_id) == 0)
            return &g_msgs[i - 1];
    }
    return NULL;
}

void store_set_msg_extra(const char *msg_id, const char *media_path, const char *quoted) {
    if (!msg_id || !msg_id[0]) return;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m) {
        if (media_path && media_path[0]) snprintf(m->media_path, sizeof(m->media_path), "%s", media_path);
        if (quoted && quoted[0]) snprintf(m->quoted, sizeof(m->quoted), "%s", quoted);
        store_save_locked();
    }
    pthread_mutex_unlock(&g_store_mu);
}

void store_set_msg_sender(const char *msg_id, const char *sender) {
    if (!msg_id || !msg_id[0] || !sender || !sender[0]) return;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m) { snprintf(m->sender, sizeof(m->sender), "%s", sender); store_save_locked(); }
    pthread_mutex_unlock(&g_store_mu);
}

void store_set_msg_reaction(const char *msg_id, const char *emoji) {
    if (!msg_id || !msg_id[0]) return;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m) { snprintf(m->reaction, sizeof(m->reaction), "%s", emoji ? emoji : ""); store_save_locked(); }
    pthread_mutex_unlock(&g_store_mu);
}

void store_edit_msg(const char *msg_id, const char *new_text) {
    if (!msg_id || !msg_id[0] || !new_text) return;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m) { snprintf(m->text, sizeof(m->text), "%s", new_text); store_save_locked(); }
    pthread_mutex_unlock(&g_store_mu);
}

int store_update_msg_status(const char *msg_id, int status) {
    if (!msg_id || !msg_id[0] || status <= 0) return 0;
    int changed = 0;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m && status > m->status) { m->status = status; changed = 1; store_save_locked(); }
    pthread_mutex_unlock(&g_store_mu);
    return changed;
}

size_t store_get_unread_ids(const char *jid, char out[][64], size_t max_out) {
    if (!jid || !jid[0] || !max_out) return 0;
    size_t cnt = 0;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = g_msg_count; i > 0 && cnt < max_out; --i) {
        const wa_chat_msg_t *m = &g_msgs[i - 1];
        if (!m->from_me && m->id[0] && m->status < WA_STATUS_READ && strcmp(m->jid, jid) == 0)
            snprintf(out[cnt++], 64, "%s", m->id);
    }
    pthread_mutex_unlock(&g_store_mu);
    return cnt;
}
