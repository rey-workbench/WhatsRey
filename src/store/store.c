#include "store.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static char g_data_dir[512] = {0};

static void ensure_dir(const char *path) {
    mkdir(path, 0700);
}

static void init_data_dir(void) {
    if (g_data_dir[0]) return;
    const char *xdg = getenv("XDG_DATA_HOME");
    const char *home = getenv("HOME");
    char base[448];
    if (xdg && xdg[0]) {
        snprintf(base, sizeof(base), "%s", xdg);
        ensure_dir(base);
    } else if (home && home[0]) {
        snprintf(base, sizeof(base), "%s/.local", home);
        ensure_dir(base);
        snprintf(base, sizeof(base), "%s/.local/share", home);
        ensure_dir(base);
    } else {
        snprintf(base, sizeof(base), ".");
    }
    snprintf(g_data_dir, sizeof(g_data_dir), "%s/wa_baileys", base);
    ensure_dir(g_data_dir);
}

void store_path(const char *name, char *out, size_t cap) {
    init_data_dir();
    snprintf(out, cap, "%s/%s", g_data_dir, name);
}

void store_jid_path(const char *prefix, const char *jid, const char *ext, char *out, size_t cap) {
    char fname[192];
    size_t pos = (size_t)snprintf(fname, sizeof(fname), "%s", prefix);
    for (size_t i = 0; jid[i] && pos + 8 < sizeof(fname); ++i) {
        char c = jid[i];
        fname[pos++] = (c == '@' || c == ':' || c == '/' || c == '\\') ? '_' : c;
    }
    snprintf(fname + pos, sizeof(fname) - pos, "%s", ext);
    store_path(fname, out, cap);
}

static pthread_mutex_t g_store_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_batch_depth = 0;
static int g_dirty_contacts = 0;
static int g_dirty_msgs = 0;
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
    if (g_batch_depth > 0) { g_dirty_contacts = 1; return; }
    char path[576];
    store_path("contacts.tsv", path, sizeof(path));
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (size_t i = 0; i < g_contact_count; ++i) {
        fprintf(f, "%s\t%s\t%s\t%lld\n",
                g_contacts[i].jid, g_contacts[i].name,
                g_contacts[i].last_msg, (long long)g_contacts[i].last_ts);
    }
    fclose(f);
    g_dirty_contacts = 0;
}

static void save_messages_locked(void) {
    if (g_batch_depth > 0) { g_dirty_msgs = 1; return; }
    char path[576];
    store_path("messages.tsv", path, sizeof(path));
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (size_t i = 0; i < g_msg_count; ++i) {
        fprintf(f, "%s\t%d\t%lld\t%s\n",
                g_msgs[i].jid, g_msgs[i].from_me,
                (long long)g_msgs[i].ts, g_msgs[i].text);
    }
    fclose(f);
    g_dirty_msgs = 0;
}

void store_begin_batch(void) {
    pthread_mutex_lock(&g_store_mu);
    g_batch_depth++;
    pthread_mutex_unlock(&g_store_mu);
}

void store_end_batch(void) {
    pthread_mutex_lock(&g_store_mu);
    if (g_batch_depth > 0) g_batch_depth--;
    if (g_batch_depth == 0) {
        if (g_dirty_contacts) save_contacts_locked();
        if (g_dirty_msgs) save_messages_locked();
    }
    pthread_mutex_unlock(&g_store_mu);
}

void store_init(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = 0;
    g_msg_count = 0;

    char path[576];
    store_path("contacts.tsv", path, sizeof(path));
    FILE *fc = fopen(path, "r");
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

    store_path("messages.tsv", path, sizeof(path));
    FILE *fm = fopen(path, "r");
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

void store_update_contact_name(const char *jid, const char *name) {
    if (!jid || !jid[0] || !name || !name[0]) return;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_contact_count; ++i) {
        if (strcmp(g_contacts[i].jid, jid) == 0) {
            sanitize_field(name, g_contacts[i].name, sizeof(g_contacts[i].name));
            save_contacts_locked();
            break;
        }
    }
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
    g_contact_count = 0;
    g_msg_count = 0;
    char path[576];
    store_path("contacts.tsv", path, sizeof(path));
    remove(path);
    store_path("messages.tsv", path, sizeof(path));
    remove(path);
    pthread_mutex_unlock(&g_store_mu);
}
