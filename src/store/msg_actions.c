#include "internal.h"

#include <stdio.h>
#include <string.h>

void store_set_msg_extra(const char *msg_id, const char *media_path, const char *quoted) {
    if (!msg_id || !msg_id[0]) return;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_msg_count; ++i) {
        if (g_msgs[i].id[0] && strcmp(g_msgs[i].id, msg_id) == 0) {
            if (media_path && media_path[0]) snprintf(g_msgs[i].media_path, sizeof(g_msgs[i].media_path), "%s", media_path);
            if (quoted && quoted[0]) snprintf(g_msgs[i].quoted, sizeof(g_msgs[i].quoted), "%s", quoted);
            store_save_locked(); break;
        }
    }
    pthread_mutex_unlock(&g_store_mu);
}

void store_set_msg_reaction(const char *msg_id, const char *emoji) {
    if (!msg_id || !msg_id[0]) return;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_msg_count; ++i) {
        if (g_msgs[i].id[0] && strcmp(g_msgs[i].id, msg_id) == 0) {
            snprintf(g_msgs[i].reaction, sizeof(g_msgs[i].reaction), "%s", emoji ? emoji : "");
            store_save_locked(); break;
        }
    }
    pthread_mutex_unlock(&g_store_mu);
}

void store_edit_msg(const char *msg_id, const char *new_text) {
    if (!msg_id || !msg_id[0] || !new_text) return;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_msg_count; ++i) {
        if (g_msgs[i].id[0] && strcmp(g_msgs[i].id, msg_id) == 0) {
            snprintf(g_msgs[i].text, sizeof(g_msgs[i].text), "%s", new_text);
            store_save_locked(); break;
        }
    }
    pthread_mutex_unlock(&g_store_mu);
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
