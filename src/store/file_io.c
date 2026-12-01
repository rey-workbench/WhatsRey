#include "internal.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

int store_ensure_contacts_locked(size_t need) {
    if (need <= g_contact_cap) return 0;
    if (need > STORE_MAX_CONTACTS) return -1;
    size_t nc = g_contact_cap ? g_contact_cap * 2 : 16;
    while (nc < need) nc *= 2;
    if (nc > STORE_MAX_CONTACTS) nc = STORE_MAX_CONTACTS;
    wa_contact_t *p = realloc(g_contacts, nc * sizeof(*p));
    if (!p) return -1;
    g_contacts = p; g_contact_cap = nc; return 0;
}

int store_ensure_msgs_locked(size_t need) {
    if (need <= g_msg_cap) return 0;
    if (need > STORE_MAX_MSGS) return -1;
    size_t nc = g_msg_cap ? g_msg_cap * 2 : 32;
    while (nc < need) nc *= 2;
    if (nc > STORE_MAX_MSGS) nc = STORE_MAX_MSGS;
    wa_chat_msg_t *p = realloc(g_msgs, nc * sizeof(*p));
    if (!p) return -1;
    g_msgs = p; g_msg_cap = nc; return 0;
}

FILE *store_open_private(const char *path) {
#ifdef _WIN32
    int fd = _open(path, _O_WRONLY | _O_CREAT | _O_TRUNC | _O_BINARY, 0600);
    FILE *file = fd >= 0 ? _fdopen(fd, "wb") : NULL;
    if (fd >= 0 && !file) _close(fd);
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    FILE *file = fd >= 0 ? fdopen(fd, "wb") : NULL;
    if (fd >= 0 && !file) close(fd);
#endif
    if (!file && fd >= 0) remove(path);
    return file;
}

int store_commit_file(FILE *file, int ok, const char *tmp, const char *path) {
    if (fclose(file) != 0) ok = 0;
#ifdef _WIN32
    if (ok && MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) return 0;
#else
    if (ok && rename(tmp, path) == 0) return 0;
#endif
    remove(tmp);
    return -1;
}

int store_write_atomic(const char *path, const void *buf, size_t len) {
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = store_open_private(tmp);
    if (!f) return -1;
    int ok = (len == 0 || fwrite(buf, 1, len, f) == len);
    return store_commit_file(f, ok, tmp, path);
}

int store_read_exact(const char *path, void *buf, size_t len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, len, f);
    fclose(f);
    return n == len ? 0 : -1;
}
