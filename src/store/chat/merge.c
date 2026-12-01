#include "store/internal.h"

#include <stdio.h>
#include <string.h>

void store_merge_jid(const char *old_jid, const char *new_jid) {
    if (!old_jid || !new_jid || !old_jid[0] || !new_jid[0] || strcmp(old_jid, new_jid) == 0) return;
    pthread_mutex_lock(&g_store_mu);
    int changed = 0;
    size_t dst = 0;
    for (size_t i = 0; i < g_msg_count; ++i) {
        if (strcmp(g_msgs[i].jid, old_jid) == 0) {
            snprintf(g_msgs[i].jid, sizeof(g_msgs[i].jid), "%s", new_jid);
            changed = 1;
        }
        int dup = 0;
        for (size_t j = 0; j < dst; ++j) {
            if (g_msgs[j].ts == g_msgs[i].ts && g_msgs[j].from_me == g_msgs[i].from_me &&
                strcmp(g_msgs[j].jid, g_msgs[i].jid) == 0 &&
                strcmp(g_msgs[j].text, g_msgs[i].text) == 0) {
                dup = 1;
                break;
            }
        }
        if (!dup) { if (dst != i) g_msgs[dst] = g_msgs[i]; dst++; }
        else changed = 1;
    }
    g_msg_count = dst;

    int old_idx = -1, new_idx = -1;
    for (size_t i = 0; i < g_contact_count; ++i) {
        if (strcmp(g_contacts[i].jid, old_jid) == 0) old_idx = (int)i;
        else if (strcmp(g_contacts[i].jid, new_jid) == 0) new_idx = (int)i;
    }
    if (old_idx >= 0) {
        if (new_idx < 0) {
            snprintf(g_contacts[old_idx].jid, sizeof(g_contacts[old_idx].jid), "%s", new_jid);
        } else {
            if (!g_contacts[new_idx].name[0] && g_contacts[old_idx].name[0])
                memcpy(g_contacts[new_idx].name, g_contacts[old_idx].name, sizeof(g_contacts[new_idx].name));
            if (g_contacts[old_idx].last_ts > g_contacts[new_idx].last_ts) {
                memcpy(g_contacts[new_idx].last_msg, g_contacts[old_idx].last_msg, sizeof(g_contacts[new_idx].last_msg));
                g_contacts[new_idx].last_ts = g_contacts[old_idx].last_ts;
            }
            memmove(&g_contacts[old_idx], &g_contacts[old_idx + 1],
                    (g_contact_count - (size_t)old_idx - 1) * sizeof(wa_contact_t));
            g_contact_count--;
        }
        changed = 1;
    }
    if (changed) {
        char k[160];
        snprintf(k, sizeof(k), "c:%s", old_jid); kv_del(k);
        snprintf(k, sizeof(k), "m:%s\x1F", old_jid); kv_del_prefix(k);
        for (size_t i = 0; i < g_contact_count; ++i)
            if (strcmp(g_contacts[i].jid, new_jid) == 0) { store_put_contact_kv(&g_contacts[i]); break; }
        for (size_t i = 0; i < g_msg_count; ++i)
            if (strcmp(g_msgs[i].jid, new_jid) == 0) store_put_msg_kv(&g_msgs[i]);
    }
    pthread_mutex_unlock(&g_store_mu);
}
