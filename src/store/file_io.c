#include "store.h"

#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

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
