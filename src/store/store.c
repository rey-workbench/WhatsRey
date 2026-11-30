#include "store.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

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

#define STORE_BIN_MAGIC   0x54534157U /* "WAST" */
#define STORE_BIN_VERSION 3U

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t contact_count;
    uint32_t msg_count;
} store_hdr_t;

static pthread_mutex_t g_store_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_batch_depth = 0;
static int g_dirty = 0;
static wa_contact_t g_contacts[STORE_MAX_CONTACTS];
static size_t g_contact_count = 0;
static wa_chat_msg_t g_msgs[STORE_MAX_MSGS];
static size_t g_msg_count = 0;

static void sanitize_field(const char *in, char *out, size_t cap) {
    snprintf(out, cap, "%s", in);
}

static void flatten_preview(const char *in, char *out, size_t cap) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < cap; ++i) {
        char c = in[i];
        out[j++] = (c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
    }
    out[j] = '\0';
}

static void save_store_locked(void) {
    if (g_batch_depth > 0) { g_dirty = 1; return; }
    char path[576], tmp[592];
    store_path("store.bin", path, sizeof(path));
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); return; }
    store_hdr_t hdr = {STORE_BIN_MAGIC, STORE_BIN_VERSION, (uint32_t)g_contact_count, (uint32_t)g_msg_count};
    int ok = fwrite(&hdr, sizeof(hdr), 1, f) == 1 &&
             (g_contact_count == 0 || fwrite(g_contacts, sizeof(wa_contact_t), g_contact_count, f) == g_contact_count) &&
             (g_msg_count == 0 || fwrite(g_msgs, sizeof(wa_chat_msg_t), g_msg_count, f) == g_msg_count);
    fclose(f);
    if (ok) rename(tmp, path);
    else remove(tmp);
    g_dirty = 0;
}

void store_begin_batch(void) {
    pthread_mutex_lock(&g_store_mu);
    g_batch_depth++;
    pthread_mutex_unlock(&g_store_mu);
}

void store_end_batch(void) {
    pthread_mutex_lock(&g_store_mu);
    if (g_batch_depth > 0) g_batch_depth--;
    if (g_batch_depth == 0 && g_dirty) save_store_locked();
    pthread_mutex_unlock(&g_store_mu);
}

void store_init(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = 0;
    g_msg_count = 0;
    char path[576];
    store_path("store.bin", path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (f) {
        store_hdr_t hdr = {0};
        int valid = fread(&hdr, sizeof(hdr), 1, f) == 1 &&
                    hdr.magic == STORE_BIN_MAGIC && hdr.version == STORE_BIN_VERSION &&
                    hdr.contact_count <= STORE_MAX_CONTACTS && hdr.msg_count <= STORE_MAX_MSGS;
        if (valid) {
            if (hdr.contact_count == 0 ||
                fread(g_contacts, sizeof(wa_contact_t), hdr.contact_count, f) == hdr.contact_count) {
                g_contact_count = hdr.contact_count;
            }
            if (hdr.msg_count == 0 ||
                fread(g_msgs, sizeof(wa_chat_msg_t), hdr.msg_count, f) == hdr.msg_count) {
                g_msg_count = hdr.msg_count;
            }
        }
        fclose(f);
        if (!valid) remove(path);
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
    save_store_locked();
    pthread_mutex_unlock(&g_store_mu);
}

void store_update_contact_name(const char *jid, const char *name) {
    if (!jid || !jid[0] || !name || !name[0]) return;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = 0; i < g_contact_count; ++i) {
        if (strcmp(g_contacts[i].jid, jid) == 0) {
            sanitize_field(name, g_contacts[i].name, sizeof(g_contacts[i].name));
            save_store_locked();
            break;
        }
    }
    pthread_mutex_unlock(&g_store_mu);
}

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
    if (changed) save_store_locked();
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
    sanitize_field(text, m->text, sizeof(m->text));

    wa_contact_t *c = find_or_add_contact_locked(jid);
    if (c && ts >= c->last_ts) {
        flatten_preview(m->text, c->last_msg, sizeof(c->last_msg));
        c->last_ts = ts;
    }
    save_store_locked();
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
    store_path("store.bin", path, sizeof(path));
    remove(path);
    store_path("contacts.tsv", path, sizeof(path));
    remove(path);
    store_path("messages.tsv", path, sizeof(path));
    remove(path);
    pthread_mutex_unlock(&g_store_mu);
}
