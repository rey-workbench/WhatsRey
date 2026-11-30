#include "internal.h"
#include "config/app.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct { uint32_t magic, version, contact_count, msg_count; } store_hdr_t;
typedef struct { char jid[128], name[128], last_msg[256]; int64_t last_ts; } contact_v4_t;
typedef struct { char jid[128], id[64]; int from_me, status; int64_t ts; char text[512]; } msg_v4_t;

pthread_mutex_t g_store_mu = PTHREAD_MUTEX_INITIALIZER;
int g_batch_depth = 0, g_dirty = 0;
wa_contact_t *g_contacts = NULL;
size_t g_contact_count = 0, g_contact_cap = 0, g_msg_count = 0, g_msg_cap = 0;
wa_chat_msg_t *g_msgs = NULL;
static char g_data_dir[512] = {0};

static void init_data_dir(void) {
    if (g_data_dir[0]) return;
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    char base[448];
    if (xdg && xdg[0]) { snprintf(base, sizeof(base), "%s", xdg); mkdir(base, 0700); }
    else if (home && home[0]) {
        snprintf(base, sizeof(base), "%s/.local", home); mkdir(base, 0700);
        snprintf(base, sizeof(base), "%s/.local/share", home); mkdir(base, 0700);
    } else snprintf(base, sizeof(base), ".");
    snprintf(g_data_dir, sizeof(g_data_dir), "%s/%s", base, APP_DATA_SUBDIR);
    mkdir(g_data_dir, 0700);
}

void store_path(const char *name, char *out, size_t cap) { init_data_dir(); snprintf(out, cap, "%s/%s", g_data_dir, name); }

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

void store_save_locked(void) {
    if (g_batch_depth > 0) { g_dirty = 1; return; }
    char path[576], tmp[592];
    store_path("store.bin", path, sizeof(path)); snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return;
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); return; }
    store_hdr_t hdr = {STORE_BIN_MAGIC, STORE_BIN_VERSION, (uint32_t)g_contact_count, (uint32_t)g_msg_count};
    int ok = fwrite(&hdr, sizeof(hdr), 1, f) == 1 &&
             (!g_contact_count || fwrite(g_contacts, sizeof(wa_contact_t), g_contact_count, f) == g_contact_count) &&
             (!g_msg_count || fwrite(g_msgs, sizeof(wa_chat_msg_t), g_msg_count, f) == g_msg_count);
    fclose(f);
    if (ok) rename(tmp, path); else remove(tmp);
    g_dirty = 0;
}

void store_init(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = g_msg_count = 0;
    char path[576]; store_path("store.bin", path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (f) {
        store_hdr_t hdr = {0};
        int ok = fread(&hdr, sizeof(hdr), 1, f) == 1 && hdr.magic == STORE_BIN_MAGIC &&
                 (hdr.version == STORE_BIN_VERSION || hdr.version == 4U) &&
                 hdr.contact_count <= STORE_MAX_CONTACTS && hdr.msg_count <= STORE_MAX_MSGS;
        if (ok && hdr.version == STORE_BIN_VERSION) {
            if (hdr.contact_count && store_ensure_contacts_locked(hdr.contact_count) == 0 &&
                fread(g_contacts, sizeof(wa_contact_t), hdr.contact_count, f) == hdr.contact_count)
                g_contact_count = hdr.contact_count;
            if (hdr.msg_count && store_ensure_msgs_locked(hdr.msg_count) == 0 &&
                fread(g_msgs, sizeof(wa_chat_msg_t), hdr.msg_count, f) == hdr.msg_count)
                g_msg_count = hdr.msg_count;
        } else if (ok && hdr.version == 4U) {
            if (store_ensure_contacts_locked(hdr.contact_count) == 0)
                for (size_t i = 0; i < hdr.contact_count; ++i) {
                    contact_v4_t c4; if (fread(&c4, sizeof(c4), 1, f) != 1) break;
                    memset(&g_contacts[i], 0, sizeof(g_contacts[i]));
                    memcpy(&g_contacts[i], &c4, sizeof(c4)); g_contact_count = i + 1;
                }
            if (store_ensure_msgs_locked(hdr.msg_count) == 0)
                for (size_t i = 0; i < hdr.msg_count; ++i) {
                    msg_v4_t m4; if (fread(&m4, sizeof(m4), 1, f) != 1) break;
                    memset(&g_msgs[i], 0, sizeof(g_msgs[i]));
                    memcpy(g_msgs[i].jid, m4.jid, sizeof(m4.jid)); memcpy(g_msgs[i].id, m4.id, sizeof(m4.id));
                    g_msgs[i].from_me = m4.from_me; g_msgs[i].status = m4.status; g_msgs[i].ts = m4.ts;
                    memcpy(g_msgs[i].text, m4.text, sizeof(m4.text)); g_msg_count = i + 1;
                }
        }
        fclose(f);
        if (!ok) remove(path); else if (hdr.version == 4U) store_save_locked();
    }
    pthread_mutex_unlock(&g_store_mu);
}
