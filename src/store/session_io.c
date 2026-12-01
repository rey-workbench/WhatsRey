#include "session.h"
#include "store.h"

#include <stdio.h>
#include <string.h>

static void norm_sig_jid(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "%s", jid ? jid : "");
    char *z = strstr(out, ":0@");
    if (z) memmove(z, z + 2, strlen(z + 2) + 1);
}

static int read_migrating(const char *name, void *buf, size_t len) {
    char path[576];
    store_path(name, path, sizeof(path));
    if (store_read_exact(path, buf, len) == 0) return 0;
    if (store_read_exact(name, buf, len) != 0) return -1;
    store_write_atomic(path, buf, len);
    return 0;
}

int session_load(wa_session_t *s) {
    if (read_migrating(WA_SESSION_FILE, s, sizeof(*s)) != 0) return -1;
    return (s->magic == WA_SESSION_MAGIC && s->version == 1) ? 0 : -1;
}

int session_save(const wa_session_t *s) {
    char path[576];
    store_path(WA_SESSION_FILE, path, sizeof(path));
    return store_write_atomic(path, s, sizeof(*s));
}

int session_load_sig(const char *jid, wa_signal_session_t *s) {
    char norm[160], path[576];
    norm_sig_jid(jid, norm, sizeof(norm));
    store_jid_path("sig_", norm, ".bin", path, sizeof(path));
    if (store_read_exact(path, s, sizeof(*s)) == 0) return 0;
    if (strcmp(norm, jid) != 0) {
        store_jid_path("sig_", jid, ".bin", path, sizeof(path));
        return store_read_exact(path, s, sizeof(*s));
    }
    return -1;
}

void session_save_sig(const char *jid, const wa_signal_session_t *s) {
    char norm[160], path[576];
    norm_sig_jid(jid, norm, sizeof(norm));
    store_jid_path("sig_", norm, ".bin", path, sizeof(path));
    store_write_atomic(path, s, sizeof(*s));
}

void session_del_sig(const char *jid) {
    if (!jid || !jid[0]) return;
    char norm[160], path[576];
    norm_sig_jid(jid, norm, sizeof(norm));
    store_jid_path("sig_", norm, ".bin", path, sizeof(path)); remove(path);
    if (strcmp(norm, jid) != 0) { store_jid_path("sig_", jid, ".bin", path, sizeof(path)); remove(path); }
}

size_t session_load_adv_acc(uint8_t *buf, size_t cap) {
    char path[576];
    store_path(WA_ADV_ACC_FILE, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, cap, f);
    fclose(f);
    return n;
}

void session_save_adv_acc(const uint8_t *buf, size_t len) {
    char path[576];
    store_path(WA_ADV_ACC_FILE, path, sizeof(path));
    store_write_atomic(path, buf, len);
}
