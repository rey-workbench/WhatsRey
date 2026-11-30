#include "store/session.h"
#include "store/store.h"

#include <stdio.h>

static void sk_path(const char *gid, const char *sender, char *out, size_t cap) {
    char key[256];
    snprintf(key, sizeof(key), "%s_%s", gid ? gid : "", sender ? sender : "");
    store_jid_path("sk_", key, ".bin", out, cap);
}

int session_load_sk(const char *group_id, const char *sender_jid, wa_sender_key_t *sk) {
    char p[576];
    sk_path(group_id, sender_jid, p, sizeof(p));
    return store_read_exact(p, sk, sizeof(*sk));
}

void session_save_sk(const char *group_id, const char *sender_jid, const wa_sender_key_t *sk) {
    char p[576];
    sk_path(group_id, sender_jid, p, sizeof(p));
    store_write_atomic(p, sk, sizeof(*sk));
}
