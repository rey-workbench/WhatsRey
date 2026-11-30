#include "store.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CONTACTS_FILE "contacts.tsv"
#define MESSAGES_FILE "messages.tsv"

static pthread_mutex_t g_store_mu = PTHREAD_MUTEX_INITIALIZER;
static wa_contact_t g_contacts[STORE_MAX_CONTACTS];
static size_t g_contact_count = 0;
static wa_chat_msg_t g_msgs[STORE_MAX_MSGS];
static size_t g_msg_count = 0;

static void sanitize_field(const char *in, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < cap; ++i) {
        char c = in[i];
        out[j++] = (c == '\t' || c == '\n' || c == '\r') ? ' ' : c;
    }
    out[j] = '\0';
}

static void save_contacts_locked(void) {
    FILE *f = fopen(CONTACTS_FILE, "w");
    if (!f) return;
    for (size_t i = 0; i < g_contact_count; ++i) {
        fprintf(f, "%s\t%s\t%s\t%lld\n",
                g_contacts[i].jid, g_contacts[i].name,
                g_contacts[i].last_msg, (long long)g_contacts[i].last_ts);
    }
    fclose(f);
}

static void save_messages_locked(void) {
    FILE *f = fopen(MESSAGES_FILE, "w");
    if (!f) return;
    for (size_t i = 0; i < g_msg_count; ++i) {
        fprintf(f, "%s\t%d\t%lld\t%s\n",
                g_msgs[i].jid, g_msgs[i].from_me,
                (long long)g_msgs[i].ts, g_msgs[i].text);
    }
    fclose(f);
}

void store_init(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = 0;
    g_msg_count = 0;

    FILE *fc = fopen(CONTACTS_FILE, "r");
    if (fc) {
        char line[1024];
        while (fgets(line, sizeof(line), fc) && g_contact_count < STORE_MAX_CONTACTS) {
            line[strcspn(line, "\r\n")] = '\0';
            char *p1 = strchr(line, '\t');
            char *p2 = p1 ? strchr(p1 + 1, '\t') : NULL;
            char *p3 = p2 ? strchr(p2 + 1, '\t') : NULL;
            if (!p1 || !p2 || !p3) continue;
            *p1 = *p2 = *p3 = '\0';
            wa_contact_t *c = &g_contacts[g_contact_count++];
            snprintf(c->jid, sizeof(c->jid), "%.*s", (int)(sizeof(c->jid) - 1), line);
            snprintf(c->name, sizeof(c->name), "%.*s", (int)(sizeof(c->name) - 1), p1 + 1);
            snprintf(c->last_msg, sizeof(c->last_msg), "%.*s", (int)(sizeof(c->last_msg) - 1), p2 + 1);
            c->last_ts = atoll(p3 + 1);
        }
        fclose(fc);
    }

    FILE *fm = fopen(MESSAGES_FILE, "r");
    if (fm) {
        char line[1024];
        while (fgets(line, sizeof(line), fm) && g_msg_count < STORE_MAX_MSGS) {
            line[strcspn(line, "\r\n")] = '\0';
            char *p1 = strchr(line, '\t');
            char *p2 = p1 ? strchr(p1 + 1, '\t') : NULL;
            char *p3 = p2 ? strchr(p2 + 1, '\t') : NULL;
            if (!p1 || !p2 || !p3) continue;
            *p1 = *p2 = *p3 = '\0';
            wa_chat_msg_t *m = &g_msgs[g_msg_count++];
            snprintf(m->jid, sizeof(m->jid), "%.*s", (int)(sizeof(m->jid) - 1), line);
            m->from_me = atoi(p1 + 1);
            m->ts = atoll(p2 + 1);
            snprintf(m->text, sizeof(m->text), "%.*s", (int)(sizeof(m->text) - 1), p3 + 1);
        }
        fclose(fm);
    }
    pthread_mutex_unlock(&g_store_mu);
}

static wa_contact_t *find_or_add_contact_locked(const char *jid) {
    for (size_t i = 0; i < g_contact_count; ++i) {
        if (strcmp(g_contacts[i].jid, jid) == 0) return &g_contacts[i];
    }
    if (g_contact_count >= STORE_MAX_CONTACTS) return NULL;
    wa_contact_t *c = &g_contacts[g_contact_count++];
    memset(c, 0, sizeof(*c));
    snprintf(c->jid, sizeof(c->jid), "%s", jid);
    return c;
}

void store_upsert_contact(const char *jid, const char *name) {
    if (!jid || !jid[0]) return;
    pthread_mutex_lock(&g_store_mu);
    wa_contact_t *c = find_or_add_contact_locked(jid);
    if (c && name && name[0]) {
        sanitize_field(name, c->name, sizeof(c->name));
    }
    save_contacts_locked();
    pthread_mutex_unlock(&g_store_mu);
}

void store_add_message(const char *jid, int from_me, int64_t ts, const char *text) {
    if (!jid || !jid[0] || !text) return;
    if (ts <= 0) ts = (int64_t)time(NULL);
    pthread_mutex_lock(&g_store_mu);
    if (g_msg_count >= STORE_MAX_MSGS) {
        memmove(&g_msgs[0], &g_msgs[1], (STORE_MAX_MSGS - 1) * sizeof(wa_chat_msg_t));
        g_msg_count = STORE_MAX_MSGS - 1;
    }
    wa_chat_msg_t *m = &g_msgs[g_msg_count++];
    snprintf(m->jid, sizeof(m->jid), "%s", jid);
    m->from_me = from_me;
    m->ts = ts;
    sanitize_field(text, m->text, sizeof(m->text));

    wa_contact_t *c = find_or_add_contact_locked(jid);
    if (c) {
        snprintf(c->last_msg, sizeof(c->last_msg), "%s", m->text);
        c->last_ts = ts;
    }
    save_messages_locked();
    save_contacts_locked();
    pthread_mutex_unlock(&g_store_mu);
}

size_t store_get_contacts(wa_contact_t *out, size_t max_out) {
    pthread_mutex_lock(&g_store_mu);
    size_t n = g_contact_count < max_out ? g_contact_count : max_out;
    if (n > 0) memcpy(out, g_contacts, n * sizeof(wa_contact_t));
    pthread_mutex_unlock(&g_store_mu);
    return n;
}

size_t store_get_messages(const char *jid, wa_chat_msg_t *out, size_t max_out) {
    if (!jid) return 0;
    pthread_mutex_lock(&g_store_mu);
    size_t cnt = 0;
    for (size_t i = 0; i < g_msg_count && cnt < max_out; ++i) {
        if (strcmp(g_msgs[i].jid, jid) == 0) {
            out[cnt++] = g_msgs[i];
        }
    }
    pthread_mutex_unlock(&g_store_mu);
    return cnt;
}

void store_clear(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = 0;
    g_msg_count = 0;
    remove(CONTACTS_FILE);
    remove(MESSAGES_FILE);
    pthread_mutex_unlock(&g_store_mu);
}
