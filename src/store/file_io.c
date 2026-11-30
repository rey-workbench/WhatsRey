#include "internal.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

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

int store_write_atomic(const char *path, const void *buf, size_t len) {
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return -1;
    FILE *f = fdopen(fd, "wb");
    if (!f) { close(fd); remove(tmp); return -1; }
    int ok = (len == 0 || fwrite(buf, 1, len, f) == len);
    fclose(f);
    if (!ok || rename(tmp, path) != 0) { remove(tmp); return -1; }
    return 0;
}

int store_read_exact(const char *path, void *buf, size_t len) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, len, f);
    fclose(f);
    return n == len ? 0 : -1;
}
