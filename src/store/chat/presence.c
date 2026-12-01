#include "store/internal.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct { char jid[128]; int state; int64_t last_seen, updated_at; } pres_entry_t;

static pres_entry_t g_pres[STORE_MAX_CONTACTS];
static size_t g_pres_count = 0;

static void strip_dev(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "%s", jid ? jid : "");
    char *col = strchr(out, ':'), *at = strchr(out, '@');
    if (col && at && col < at) memmove(col, at, strlen(at) + 1);
}

void store_set_presence(const char *jid, int state, int64_t last_seen) {
    if (!jid || !jid[0]) return;
    char norm[128];
    strip_dev(jid, norm, sizeof(norm));
    pthread_mutex_lock(&g_store_mu);
    size_t idx = g_pres_count;
    for (size_t i = 0; i < g_pres_count; ++i)
        if (strcmp(g_pres[i].jid, norm) == 0) { idx = i; break; }
    if (idx < STORE_MAX_CONTACTS) {
        if (idx == g_pres_count) {
            snprintf(g_pres[idx].jid, sizeof(g_pres[idx].jid), "%s", norm);
            g_pres[idx].last_seen = 0;
            g_pres_count++;
        }
        g_pres[idx].state = state;
        g_pres[idx].updated_at = (int64_t)time(NULL);
        if (last_seen > 0) g_pres[idx].last_seen = last_seen;
        else if (state == WA_PRES_UNAVAILABLE && last_seen == -1) g_pres[idx].last_seen = 0;
    }
    pthread_mutex_unlock(&g_store_mu);
}

int store_get_presence(const char *jid, int *state_out, int64_t *last_seen_out) {
    if (!jid || !jid[0]) return -1;
    char norm[128];
    strip_dev(jid, norm, sizeof(norm));
    int found = -1;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_pres_count; ++i) {
        if (strcmp(g_pres[i].jid, norm) == 0) {
            if ((g_pres[i].state == WA_PRES_COMPOSING || g_pres[i].state == WA_PRES_RECORDING) &&
                (int64_t)time(NULL) - g_pres[i].updated_at > 15)
                g_pres[i].state = WA_PRES_AVAILABLE;
            if (state_out) *state_out = g_pres[i].state;
            if (last_seen_out) *last_seen_out = g_pres[i].last_seen;
            found = 0;
            break;
        }
    }
    pthread_mutex_unlock(&g_store_mu);
    return found;
}
