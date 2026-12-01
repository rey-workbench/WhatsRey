#include "store/internal.h"

#include <stdio.h>
#include <string.h>

void store_begin_batch(void) { pthread_mutex_lock(&g_store_mu); g_batch_depth++; pthread_mutex_unlock(&g_store_mu); }
void store_end_batch(void) {
    pthread_mutex_lock(&g_store_mu);
    if (g_batch_depth > 0) g_batch_depth--;
    if (g_batch_depth == 0) { if (g_dirty) store_save_locked(); store_book_flush(); }
    pthread_mutex_unlock(&g_store_mu);
}

void store_flatten_preview(const char *in, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < cap; ++i) out[j++] = (in[i] == '\n' || in[i] == '\r' || in[i] == '\t') ? ' ' : in[i];
    out[j] = '\0';
}

wa_contact_t *store_find_or_add_locked(const char *jid) {
    for (size_t i = 0; i < g_contact_count; ++i)
        if (strcmp(g_contacts[i].jid, jid) == 0) return &g_contacts[i];
    if (store_ensure_contacts_locked(g_contact_count + 1) != 0) return NULL;
    wa_contact_t *c = &g_contacts[g_contact_count++];
    memset(c, 0, sizeof(*c)); snprintf(c->jid, sizeof(c->jid), "%s", jid);
    const char *bn = store_book_get(jid);
    if (bn) snprintf(c->name, sizeof(c->name), "%s", bn);
    return c;
}

void store_upsert_contact(const char *jid, const char *name) {
    if (!jid || !jid[0]) return;
    pthread_mutex_lock(&g_store_mu);
    size_t prev = g_contact_count; wa_contact_t *c = store_find_or_add_locked(jid);
    int chg = (g_contact_count != prev);
    if (c && name && name[0] && strcmp(name, "~") != 0 && !c->name[0]) { snprintf(c->name, sizeof(c->name), "%s", name); chg = 1; }
    if (chg && c) store_put_contact_kv(c);
    pthread_mutex_unlock(&g_store_mu);
}

void store_update_contact_name(const char *jid, const char *name) {
    if (!jid || !jid[0] || !name || !name[0]) return;
    pthread_mutex_lock(&g_store_mu);
    store_book_put(jid, name);
    for (size_t i = 0; i < g_contact_count; ++i)
        if (strcmp(g_contacts[i].jid, jid) == 0 && strcmp(g_contacts[i].name, name) != 0) { snprintf(g_contacts[i].name, sizeof(g_contacts[i].name), "%s", name); store_put_contact_kv(&g_contacts[i]); break; }
    pthread_mutex_unlock(&g_store_mu);
}

int store_get_contact_name(const char *jid, char *out, size_t cap) {
    if (!jid || !out || cap == 0) return -1;
    out[0] = '\0';
    pthread_mutex_lock(&g_store_mu);
    int found = -1;
    for (size_t i = 0; i < g_contact_count; ++i) {
        if (strcmp(g_contacts[i].jid, jid) == 0 && g_contacts[i].name[0]) {
            snprintf(out, cap, "%s", g_contacts[i].name);
            found = 0;
            break;
        }
    }
    pthread_mutex_unlock(&g_store_mu);
    return found;
}

void store_mark_read(const char *jid) {
    if (!jid || !jid[0]) return;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_contact_count; ++i) {
        if (strcmp(g_contacts[i].jid, jid) == 0 && g_contacts[i].unread > 0) {
            g_contacts[i].unread = 0; store_put_contact_kv(&g_contacts[i]); break;
        }
    }
    pthread_mutex_unlock(&g_store_mu);
}

void store_inc_unread(const char *jid, int delta) {
    if (!jid || !jid[0] || delta <= 0) return;
    pthread_mutex_lock(&g_store_mu);
    wa_contact_t *c = store_find_or_add_locked(jid);
    if (c) { c->unread += delta; store_put_contact_kv(c); }
    pthread_mutex_unlock(&g_store_mu);
}

size_t store_get_contacts(wa_contact_t *out, size_t max_out) {
    pthread_mutex_lock(&g_store_mu);
    size_t n = g_contact_count < max_out ? g_contact_count : max_out;
    if (n > 0) memcpy(out, g_contacts, n * sizeof(wa_contact_t));
    pthread_mutex_unlock(&g_store_mu);
    for (size_t i = 1; i < n; ++i) {
        wa_contact_t key = out[i];
        size_t j = i;
        while (j > 0 && out[j - 1].last_ts < key.last_ts) {
            out[j] = out[j - 1];
            j--;
        }
        out[j] = key;
    }
    return n;
}
