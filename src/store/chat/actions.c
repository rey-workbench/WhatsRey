#include "store/internal.h"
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
        store_put_msg_kv(m);
    }
    pthread_mutex_unlock(&g_store_mu);
}

void store_set_msg_sender(const char *msg_id, const char *sender) {
    if (!msg_id || !msg_id[0] || !sender || !sender[0]) return;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m) {
        snprintf(m->sender, sizeof(m->sender), "%s", sender);
        for (size_t i = 0; i < g_contact_count; ++i) {
            if (strcmp(g_contacts[i].jid, m->jid) == 0 && m->ts >= g_contacts[i].last_ts) {
                const char *sp = strstr(sender, "  +");
                int slen = sp ? (int)(sp - sender) : (int)strlen(sender);
                if (slen > 64) slen = 64;
                char line[330]; snprintf(line, sizeof(line), "%.*s: %.255s", slen, sender, m->text);
                store_flatten_preview(line, g_contacts[i].last_msg, sizeof(g_contacts[i].last_msg));
                store_put_contact_kv(&g_contacts[i]); break;
            }
        }
        store_put_msg_kv(m);
    }
    pthread_mutex_unlock(&g_store_mu);
}

void store_set_msg_reaction(const char *msg_id, const char *emoji) {
    if (!msg_id || !msg_id[0]) return;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m) { snprintf(m->reaction, sizeof(m->reaction), "%s", emoji ? emoji : ""); store_put_msg_kv(m); }
    pthread_mutex_unlock(&g_store_mu);
}

void store_edit_msg(const char *msg_id, const char *new_text) {
    if (!msg_id || !msg_id[0] || !new_text) return;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m) { snprintf(m->text, sizeof(m->text), "%s", new_text); store_put_msg_kv(m); }
    pthread_mutex_unlock(&g_store_mu);
}

int store_update_msg_status(const char *msg_id, int status) {
    if (!msg_id || !msg_id[0] || status <= 0) return 0;
    int changed = 0;
    pthread_mutex_lock(&g_store_mu);
    wa_chat_msg_t *m = find_msg_locked(msg_id);
    if (m && status > m->status) { m->status = status; changed = 1; store_put_msg_kv(m); }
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

int store_get_last_msg_status(const char *jid) {
    if (!jid || !jid[0]) return 0;
    int st = 0; int64_t target_ts = 0, best_ts = -1;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_contact_count; ++i)
        if (strcmp(g_contacts[i].jid, jid) == 0) { target_ts = g_contacts[i].last_ts; break; }
    for (size_t i = g_msg_count; i > 0; --i) {
        const wa_chat_msg_t *m = &g_msgs[i - 1];
        if (strcmp(m->jid, jid) != 0) continue;
        if (target_ts > 0 && m->ts == target_ts) {
            st = m->from_me ? (m->status > 0 ? m->status : WA_STATUS_SERVER_ACK) : 0; break;
        }
        if (m->ts > best_ts) { best_ts = m->ts; st = m->from_me ? (m->status > 0 ? m->status : WA_STATUS_SERVER_ACK) : 0; }
    }
    pthread_mutex_unlock(&g_store_mu);
    return st;
}
