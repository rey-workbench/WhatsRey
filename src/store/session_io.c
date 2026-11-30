#include "session.h"
#include "store.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int write_0600(const char *path, const void *buf, size_t len) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return -1;
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); return -1; }
    size_t n = fwrite(buf, 1, len, f);
    fclose(f);
    return n == len ? 0 : -1;
}

static int read_exact(const char *name, void *buf, size_t len) {
    char path[576];
    store_path(name, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (f) {
        size_t n = fread(buf, 1, len, f);
        fclose(f);
        return n == len ? 0 : -1;
    }
    f = fopen(name, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, len, f);
    fclose(f);
    if (n != len) return -1;
    write_0600(path, buf, len);
    return 0;
}

int session_load(wa_session_t *s) {
    if (read_exact(WA_SESSION_FILE, s, sizeof(*s)) != 0) return -1;
    return (s->magic == WA_SESSION_MAGIC && s->version == 1) ? 0 : -1;
}

int session_save(const wa_session_t *s) {
    char path[576];
    store_path(WA_SESSION_FILE, path, sizeof(path));
    return write_0600(path, s, sizeof(*s));
}

int session_load_sig(const char *jid, wa_signal_session_t *s) {
    char path[576];
    store_jid_path("sig_", jid, ".bin", path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(s, 1, sizeof(*s), f);
    fclose(f);
    return n == sizeof(*s) ? 0 : -1;
}

void session_save_sig(const char *jid, const wa_signal_session_t *s) {
    char path[576];
    store_jid_path("sig_", jid, ".bin", path, sizeof(path));
    write_0600(path, s, sizeof(*s));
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
    write_0600(path, buf, len);
}
