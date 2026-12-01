#include "store/session.h"
#include "store/store.h"

#include <stdio.h>
#include <string.h>

static void norm_sig_jid(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "%s", jid ? jid : "");
    char *z = strstr(out, ":0@");
    if (z) memmove(z, z + 2, strlen(z + 2) + 1);
}

int session_load(wa_session_t *s) {
    if (kv_get("session", s, sizeof(*s), NULL) != 0) return -1;
    return (s->magic == WA_SESSION_MAGIC && s->version == 1) ? 0 : -1;
}

int session_save(const wa_session_t *s) {
    return kv_put("session", s, sizeof(*s));
}

int session_load_sig(const char *jid, wa_signal_session_t *s) {
    char norm[160], k[192];
    norm_sig_jid(jid, norm, sizeof(norm));
    snprintf(k, sizeof(k), "sig_%s", norm);
    if (kv_get(k, s, sizeof(*s), NULL) == 0) return 0;
    if (strcmp(norm, jid) != 0) {
        snprintf(k, sizeof(k), "sig_%s", jid);
        return kv_get(k, s, sizeof(*s), NULL);
    }
    return -1;
}

void session_save_sig(const char *jid, const wa_signal_session_t *s) {
    char norm[160], k[192];
    norm_sig_jid(jid, norm, sizeof(norm));
    snprintf(k, sizeof(k), "sig_%s", norm);
    kv_put(k, s, sizeof(*s));
}

void session_del_sig(const char *jid) {
    if (!jid || !jid[0]) return;
    char norm[160], k[192];
    norm_sig_jid(jid, norm, sizeof(norm));
    snprintf(k, sizeof(k), "sig_%s", norm); kv_del(k);
    if (strcmp(norm, jid) != 0) { snprintf(k, sizeof(k), "sig_%s", jid); kv_del(k); }
}

size_t session_load_adv_acc(uint8_t *buf, size_t cap) {
    size_t n = 0;
    return kv_get("adv_acc", buf, cap, &n) == 0 ? n : 0;
}

void session_save_adv_acc(const uint8_t *buf, size_t len) {
    kv_put("adv_acc", buf, len);
}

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
