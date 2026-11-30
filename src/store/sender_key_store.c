#include "store/session.h"
#include "store/internal.h"
#include "store/store.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void sk_path(const char *gid, const char *sender, char *out, size_t cap) {
    char key[256];
    snprintf(key, sizeof(key), "%s_%s", gid ? gid : "", sender ? sender : "");
    store_jid_path("sk_", key, ".bin", out, cap);
}

int session_load_sk(const char *group_id, const char *sender_jid, wa_sender_key_t *sk) {
    char p[576]; sk_path(group_id, sender_jid, p, sizeof(p));
    FILE *f = fopen(p, "rb");
    if (!f) return -1;
    size_t n = fread(sk, 1, sizeof(*sk), f);
    fclose(f);
    return n == sizeof(*sk) ? 0 : -1;
}

void session_save_sk(const char *group_id, const char *sender_jid, const wa_sender_key_t *sk) {
    char p[576], tmp[600]; sk_path(group_id, sender_jid, p, sizeof(p));
    snprintf(tmp, sizeof(tmp), "%s.tmp", p);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    fwrite(sk, 1, sizeof(*sk), f);
    fclose(f);
    chmod(tmp, 0600);
    rename(tmp, p);
}
