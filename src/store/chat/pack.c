#include "store/internal.h"
#include <stdio.h>
#include <string.h>

static uint32_t fnv32(const char *s) {
    uint32_t h = 2166136261u;
    for (; s && *s; ++s) h = (h ^ (uint8_t)*s) * 16777619u;
    return h;
}

static void make_msg_key(const wa_chat_msg_t *m, char *out, size_t cap) {
    if (m->id[0]) snprintf(out, cap, "m:%s\x1F%016llx:%s", m->jid, (unsigned long long)m->ts, m->id);
    else snprintf(out, cap, "m:%s\x1F%016llx:%x_%08x", m->jid, (unsigned long long)m->ts, m->from_me & 1, fnv32(m->text));
}

static int put_s(uint8_t *b, size_t *pos, size_t cap, const char *s) {
    size_t n = strlen(s);
    if (*pos + 2 + n > cap) return -1;
    b[(*pos)++] = (uint8_t)(n >> 8); b[(*pos)++] = (uint8_t)(n & 0xFF);
    if (n) { memcpy(b + *pos, s, n); *pos += n; }
    return 0;
}

static int get_s(const uint8_t *b, size_t len, size_t *pos, char *dst, size_t dcap) {
    if (*pos + 2 > len) return -1;
    size_t n = ((size_t)b[*pos] << 8) | b[*pos + 1]; *pos += 2;
    if (*pos + n > len) return -1;
    size_t c = n < dcap - 1 ? n : dcap - 1;
    if (c) memcpy(dst, b + *pos, c);
    dst[c] = '\0'; *pos += n;
    return 0;
}

void store_put_contact_kv(const wa_contact_t *c) {
    if (!c || !c->jid[0]) return;
    char k[160]; snprintf(k, sizeof(k), "c:%s", c->jid);
    kv_put(k, c, sizeof(*c));
}

void store_put_msg_kv(const wa_chat_msg_t *m) {
    if (!m || !m->jid[0]) return;
    uint8_t buf[2600]; size_t pos = 0;
    buf[pos++] = (uint8_t)(m->from_me & 1);
    buf[pos++] = (uint8_t)(m->status & 0xFF);
    uint64_t ts = (uint64_t)m->ts;
    for (int i = 7; i >= 0; --i) buf[pos++] = (uint8_t)(ts >> (i * 8));
    if (put_s(buf, &pos, sizeof(buf), m->id) != 0 ||
        put_s(buf, &pos, sizeof(buf), m->text) != 0 ||
        put_s(buf, &pos, sizeof(buf), m->media_path) != 0 ||
        put_s(buf, &pos, sizeof(buf), m->reaction) != 0 ||
        put_s(buf, &pos, sizeof(buf), m->quoted) != 0 ||
        put_s(buf, &pos, sizeof(buf), m->sender) != 0) return;
    char k[256]; make_msg_key(m, k, sizeof(k));
    kv_put(k, buf, pos);
}

void store_del_msg_kv(const wa_chat_msg_t *m) {
    if (!m || !m->jid[0]) return;
    char k[256]; make_msg_key(m, k, sizeof(k));
    kv_del(k);
}

void store_delete_msg(const char *msg_id) {
    if (!msg_id || !msg_id[0]) return;
    pthread_mutex_lock(&g_store_mu);
    for (size_t i = g_msg_count; i > 0; --i) {
        if (g_msgs[i - 1].id[0] && strcmp(g_msgs[i - 1].id, msg_id) == 0) {
            store_del_msg_kv(&g_msgs[i - 1]);
            if (i < g_msg_count) memmove(&g_msgs[i - 1], &g_msgs[i], (g_msg_count - i) * sizeof(*g_msgs));
            g_msg_count--; break;
        }
    }
    pthread_mutex_unlock(&g_store_mu);
}

int store_unpack_msg(const char *jid, const uint8_t *buf, size_t len, wa_chat_msg_t *m) {
    if (!jid || !buf || len < 10 || !m) return -1;
    memset(m, 0, sizeof(*m));
    snprintf(m->jid, sizeof(m->jid), "%s", jid);
    m->from_me = buf[0]; m->status = buf[1];
    uint64_t ts = 0;
    for (int i = 0; i < 8; ++i) ts = (ts << 8) | buf[2 + i];
    m->ts = (int64_t)ts;
    size_t pos = 10;
    if (get_s(buf, len, &pos, m->id, sizeof(m->id)) != 0 ||
        get_s(buf, len, &pos, m->text, sizeof(m->text)) != 0 ||
        get_s(buf, len, &pos, m->media_path, sizeof(m->media_path)) != 0 ||
        get_s(buf, len, &pos, m->reaction, sizeof(m->reaction)) != 0 ||
        get_s(buf, len, &pos, m->quoted, sizeof(m->quoted)) != 0 ||
        get_s(buf, len, &pos, m->sender, sizeof(m->sender)) != 0) return -1;
    return 0;
}
