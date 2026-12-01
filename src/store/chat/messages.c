#include "store/internal.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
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
    for (size_t i = g_msg_count; i > 0; --i) {
        wa_chat_msg_t *cur = &g_msgs[i - 1];
        int id_match = (id && id[0] && cur->id[0] && strcmp(cur->id, id) == 0);
        int dup = id_match || (cur->ts == ts && cur->from_me == from_me &&
                               strcmp(cur->jid, jid) == 0 && strcmp(cur->text, text) == 0);
        if (dup) {
            if (status > cur->status) { cur->status = status; store_put_msg_kv(cur); }
            pthread_mutex_unlock(&g_store_mu);
            return;
        }
    }
    wa_chat_msg_t *m = NULL;
    if (g_msg_count >= STORE_MAX_MSGS) {
        size_t old = 0;
        for (size_t i = 1; i < g_msg_count; ++i) if (g_msgs[i].ts < g_msgs[old].ts) old = i;
        if (ts < g_msgs[old].ts) { pthread_mutex_unlock(&g_store_mu); return; }
        store_del_msg_kv(&g_msgs[old]);
        m = &g_msgs[old];
    } else if (store_ensure_msgs_locked(g_msg_count + 1) != 0) {
        pthread_mutex_unlock(&g_store_mu); return;
    } else m = &g_msgs[g_msg_count++];
    memset(m, 0, sizeof(*m));
    snprintf(m->jid, sizeof(m->jid), "%s", jid);
    if (id && id[0]) snprintf(m->id, sizeof(m->id), "%s", id);
    m->from_me = from_me; m->status = status; m->ts = ts;
    snprintf(m->text, sizeof(m->text), "%s", text);
    store_put_msg_kv(m);

    wa_contact_t *c = store_find_or_add_locked(jid);
    if (c) {
        if (ts >= c->last_ts) { store_flatten_preview(m->text, c->last_msg, sizeof(c->last_msg)); c->last_ts = ts; }
        store_put_contact_kv(c);
    }
    pthread_mutex_unlock(&g_store_mu);
}
void store_add_message(const char *jid, int from_me, int64_t ts, const char *text) {
    store_add_message_ex(jid, NULL, from_me, ts, from_me ? WA_STATUS_SERVER_ACK : 0, text);
}

size_t store_get_messages(const char *jid, wa_chat_msg_t *out, size_t max_out) {
    if (!jid || !max_out) return 0;
    pthread_mutex_lock(&g_store_mu);
    size_t cnt = 0;
    for (size_t i = 0; i < g_msg_count; ++i) {
        if (strcmp(g_msgs[i].jid, jid) != 0) continue;
        if (cnt < max_out) out[cnt++] = g_msgs[i];
        else {
            size_t mi = 0;
            for (size_t k = 1; k < cnt; ++k) if (out[k].ts < out[mi].ts) mi = k;
            if (g_msgs[i].ts >= out[mi].ts) out[mi] = g_msgs[i];
        }
    }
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
    free(g_contacts); g_contacts = NULL; g_contact_count = g_contact_cap = 0;
    free(g_msgs); g_msgs = NULL; g_msg_count = g_msg_cap = 0;
    kv_del("store"); kv_del_prefix("c:"); kv_del_prefix("m:");
    pthread_mutex_unlock(&g_store_mu);
}
