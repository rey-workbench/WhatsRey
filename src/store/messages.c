#include "internal.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static int ci_substr(const char *hay, const char *needle) {
    if (!needle || !needle[0]) return 0;
    size_t nl = strlen(needle);
    for (; *hay; ++hay) {
        size_t i = 0;
        while (i < nl && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return 1;
    }
    return 0;
}

void store_add_message_ex(const char *jid, const char *id, int from_me,
                          int64_t ts, int status, const char *text) {
    if (!jid || !jid[0] || !text) return;
    if (ts <= 0) ts = (int64_t)time(NULL);
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_msg_count; ++i) {
        int id_match = (id && id[0] && g_msgs[i].id[0] && strcmp(g_msgs[i].id, id) == 0);
        int dup = id_match || (g_msgs[i].ts == ts && g_msgs[i].from_me == from_me &&
                               strcmp(g_msgs[i].jid, jid) == 0 && strcmp(g_msgs[i].text, text) == 0);
        if (dup) {
            if (status > g_msgs[i].status) { g_msgs[i].status = status; store_save_locked(); }
            pthread_mutex_unlock(&g_store_mu);
            return;
        }
    }
    if (g_msg_count >= STORE_MAX_MSGS) {
        memmove(&g_msgs[0], &g_msgs[1], (STORE_MAX_MSGS - 1) * sizeof(wa_chat_msg_t));
        g_msg_count = STORE_MAX_MSGS - 1;
    }
    wa_chat_msg_t *m = &g_msgs[g_msg_count++];
    memset(m, 0, sizeof(*m));
    snprintf(m->jid, sizeof(m->jid), "%s", jid);
    if (id && id[0]) snprintf(m->id, sizeof(m->id), "%s", id);
    m->from_me = from_me; m->status = status; m->ts = ts;
    snprintf(m->text, sizeof(m->text), "%s", text);

    wa_contact_t *c = store_find_or_add_locked(jid);
    if (c && ts >= c->last_ts) { store_flatten_preview(m->text, c->last_msg, sizeof(c->last_msg)); c->last_ts = ts; }
    store_save_locked(); pthread_mutex_unlock(&g_store_mu);
}

void store_add_message(const char *jid, int from_me, int64_t ts, const char *text) {
    store_add_message_ex(jid, NULL, from_me, ts, from_me ? WA_STATUS_SERVER_ACK : 0, text);
}

int store_update_msg_status(const char *msg_id, int status) {
    if (!msg_id || !msg_id[0] || status <= 0) return 0;
    int changed = 0;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_msg_count; ++i)
        if (g_msgs[i].id[0] && strcmp(g_msgs[i].id, msg_id) == 0 && status > g_msgs[i].status) {
            g_msgs[i].status = status; changed = 1;
        }
    if (changed) store_save_locked();
    pthread_mutex_unlock(&g_store_mu);
    return changed;
}

size_t store_get_messages(const char *jid, wa_chat_msg_t *out, size_t max_out) {
    if (!jid) return 0;
    pthread_mutex_lock(&g_store_mu);
    size_t cnt = 0;
    for (size_t i = 0; i < g_msg_count && cnt < max_out; ++i)
        if (strcmp(g_msgs[i].jid, jid) == 0) out[cnt++] = g_msgs[i];
    pthread_mutex_unlock(&g_store_mu);
    for (size_t i = 1; i < cnt; ++i) {
        wa_chat_msg_t key = out[i]; size_t j = i;
        while (j > 0 && out[j - 1].ts > key.ts) { out[j] = out[j - 1]; j--; }
        out[j] = key;
    }
    return cnt;
}

size_t store_search_messages(const char *query, wa_chat_msg_t *out, size_t max_out) {
    if (!query || !query[0]) return 0;
    pthread_mutex_lock(&g_store_mu);
    size_t cnt = 0;
    for (size_t i = g_msg_count; i > 0 && cnt < max_out; --i)
        if (ci_substr(g_msgs[i - 1].text, query)) out[cnt++] = g_msgs[i - 1];
    pthread_mutex_unlock(&g_store_mu);
    return cnt;
}

void store_clear(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = g_msg_count = 0;
    char path[576]; store_path("store.bin", path, sizeof(path)); remove(path);
    pthread_mutex_unlock(&g_store_mu);
}
