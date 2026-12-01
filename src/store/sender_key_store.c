#include "store/session.h"
#include "store/store.h"

#include <stdio.h>

static void sk_key(const char *gid, const char *sender, char *out, size_t cap) {
    snprintf(out, cap, "sk_%s_%s", gid ? gid : "", sender ? sender : "");
}

int session_load_sk(const char *group_id, const char *sender_jid, wa_sender_key_t *sk) {
    char k[288]; sk_key(group_id, sender_jid, k, sizeof(k));
    return kv_get(k, sk, sizeof(*sk), NULL);
}

void session_save_sk(const char *group_id, const char *sender_jid, const wa_sender_key_t *sk) {
    char k[288]; sk_key(group_id, sender_jid, k, sizeof(k));
    kv_put(k, sk, sizeof(*sk));
}
