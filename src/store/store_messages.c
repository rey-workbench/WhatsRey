#include "store_internal.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

void store_add_message(const char *jid, int from_me, int64_t ts, const char *text) {
    if (!jid || !jid[0] || !text) return;
    if (ts <= 0) ts = (int64_t)time(NULL);
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_msg_count; ++i) {
        if (g_msgs[i].ts == ts && g_msgs[i].from_me == from_me &&
            strcmp(g_msgs[i].jid, jid) == 0 && strcmp(g_msgs[i].text, text) == 0) {
            pthread_mutex_unlock(&g_store_mu);
            return;
        }
    }
    if (g_msg_count >= STORE_MAX_MSGS) {
        memmove(&g_msgs[0], &g_msgs[1], (STORE_MAX_MSGS - 1) * sizeof(wa_chat_msg_t));
        g_msg_count = STORE_MAX_MSGS - 1;
    }
    wa_chat_msg_t *m = &g_msgs[g_msg_count++];
    snprintf(m->jid, sizeof(m->jid), "%s", jid);
    m->from_me = from_me;
    m->ts = ts;
    snprintf(m->text, sizeof(m->text), "%s", text);

    wa_contact_t *c = store_find_or_add_locked(jid);
    if (c && ts >= c->last_ts) {
        store_flatten_preview(m->text, c->last_msg, sizeof(c->last_msg));
        c->last_ts = ts;
    }
    store_save_locked();
    pthread_mutex_unlock(&g_store_mu);
}

size_t store_get_messages(const char *jid, wa_chat_msg_t *out, size_t max_out) {
    if (!jid) return 0;
    pthread_mutex_lock(&g_store_mu);
    size_t cnt = 0;
    for (size_t i = 0; i < g_msg_count && cnt < max_out; ++i) {
        if (strcmp(g_msgs[i].jid, jid) == 0) out[cnt++] = g_msgs[i];
    }
    pthread_mutex_unlock(&g_store_mu);
    for (size_t i = 1; i < cnt; ++i) {
        wa_chat_msg_t key = out[i];
        size_t j = i;
        while (j > 0 && out[j - 1].ts > key.ts) {
            out[j] = out[j - 1];
            j--;
        }
        out[j] = key;
    }
    return cnt;
}

void store_clear(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = g_msg_count = 0;
    char path[576];
    const char *files[] = {"store.bin", "contacts.tsv", "messages.tsv"};
    for (size_t i = 0; i < 3; ++i) {
        store_path(files[i], path, sizeof(path));
        remove(path);
    }
    pthread_mutex_unlock(&g_store_mu);
}
