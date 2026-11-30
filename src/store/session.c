#include "session.h"
#include "store.h"

#include <dirent.h>
#include <fcntl.h>
#include <openssl/crypto.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

wa_prekey_store_t g_prekeys = {0};

static int write_file_0600(const char *name, const void *buf, size_t len) {
    char path[576];
    store_path(name, path, sizeof(path));
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return -1;
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); return -1; }
    size_t n = fwrite(buf, 1, len, f);
    fclose(f);
    return n == len ? 0 : -1;
}

static int read_file_exact(const char *name, void *buf, size_t len) {
    char path[576];
    store_path(name, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (f) {
        size_t n = fread(buf, 1, len, f);
        fclose(f);
        return n == len ? 0 : -1;
    }
    /* Migrate legacy CWD file if present */
    f = fopen(name, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, len, f);
    fclose(f);
    if (n != len) return -1;
    write_file_0600(name, buf, len);
    return 0;
}

int session_load(wa_session_t *s) {
    if (read_file_exact(WA_SESSION_FILE, s, sizeof(*s)) != 0) return -1;
    if (s->magic != WA_SESSION_MAGIC || s->version != 1) return -1;
    return 0;
}

int session_save(const wa_session_t *s) {
    return write_file_0600(WA_SESSION_FILE, s, sizeof(*s));
}

void session_clear(void) {
    const char *files[] = {WA_SESSION_FILE, WA_PREKEY_FILE, WA_ADV_ACC_FILE, "appstate_keys.bin"};
    char path[576];
    for (size_t i = 0; i < 4; ++i) {
        remove(files[i]);
        store_path(files[i], path, sizeof(path));
        remove(path);
    }
    store_path("", path, sizeof(path));
    DIR *d = opendir(path);
    if (d) {
        struct dirent *ent;
        char spath[640];
        while ((ent = readdir(d)) != NULL) {
            if (strncmp(ent->d_name, "sig_", 4) == 0 || strncmp(ent->d_name, "pp_", 3) == 0) {
                store_path(ent->d_name, spath, sizeof(spath));
                remove(spath);
            }
        }
        closedir(d);
    }
    OPENSSL_cleanse(&g_prekeys, sizeof(g_prekeys));
    store_clear();
}

void session_load_or_init_prekeys(void) {
    if (read_file_exact(WA_PREKEY_FILE, &g_prekeys, sizeof(g_prekeys)) == 0) return;
    memset(&g_prekeys, 0, sizeof(g_prekeys));
    for (size_t i = 0; i < WA_PREKEY_COUNT; ++i) {
        g_prekeys.keys[i].id = (uint32_t)(i + 1);
        noise_x25519_keygen(&g_prekeys.keys[i].kp);
    }
    session_save_prekeys();
}

void session_save_prekeys(void) {
    write_file_0600(WA_PREKEY_FILE, &g_prekeys, sizeof(g_prekeys));
}

static void sig_name_for(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "sig_");
    size_t pos = 4;
    for (size_t i = 0; jid[i] && pos + 5 < cap; ++i) {
        char c = jid[i];
        out[pos++] = (c == '@' || c == ':' || c == '/' || c == '\\') ? '_' : c;
    }
    snprintf(out + pos, cap - pos, ".bin");
}

int session_load_sig(const char *jid, wa_signal_session_t *s) {
    char name[160];
    sig_name_for(jid, name, sizeof(name));
    return read_file_exact(name, s, sizeof(*s));
}

void session_save_sig(const char *jid, const wa_signal_session_t *s) {
    char name[160];
    sig_name_for(jid, name, sizeof(name));
    write_file_0600(name, s, sizeof(*s));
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
    write_file_0600(WA_ADV_ACC_FILE, buf, len);
}
