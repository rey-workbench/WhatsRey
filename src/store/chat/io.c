#include "store/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
typedef struct { uint32_t magic, version, contact_count, msg_count; } store_hdr_t;
typedef struct {
    char jid[128], id[64]; int from_me, status; int64_t ts;
    char text[512], media_path[192], reaction[16], quoted[128], sender[64];
} msg_v6_t;

pthread_mutex_t g_store_mu = PTHREAD_MUTEX_INITIALIZER;
int g_batch_depth = 0, g_dirty = 0;
wa_contact_t *g_contacts = NULL;
size_t g_contact_count = 0, g_contact_cap = 0, g_msg_count = 0, g_msg_cap = 0;
wa_chat_msg_t *g_msgs = NULL;

void store_jid_path(const char *prefix, const char *jid, const char *ext, char *out, size_t cap) {
    char fname[192]; size_t pos = (size_t)snprintf(fname, sizeof(fname), "%s", prefix);
    for (size_t i = 0; jid[i] && pos + 8 < sizeof(fname); ++i) {
        char c = jid[i]; fname[pos++] = (c == '@' || c == ':' || c == '/' || c == '\\') ? '_' : c;
    }
    snprintf(fname + pos, sizeof(fname) - pos, "%s", ext); store_path(fname, out, cap);
}

void store_save_locked(void) { g_dirty = 0; }
void store_flush(void) {}

static void load_c_cb(const char *k, size_t kl, const void *v, size_t vl, void *ctx) {
    (void)k; (void)kl; (void)ctx;
    if (vl == sizeof(wa_contact_t) && g_contact_count < STORE_MAX_CONTACTS &&
        store_ensure_contacts_locked(g_contact_count + 1) == 0)
        memcpy(&g_contacts[g_contact_count++], v, sizeof(wa_contact_t));
}

static void load_m_cb(const char *k, size_t kl, const void *v, size_t vl, void *ctx) {
    (void)ctx;
    if (kl <= 2 || g_msg_count >= STORE_MAX_MSGS) return;
    const char *sep = memchr(k + 2, 0x1F, kl - 2);
    if (!sep || sep == k + 2) return;
    char jid[128]; size_t jl = (size_t)(sep - (k + 2));
    if (jl >= sizeof(jid)) jl = sizeof(jid) - 1;
    memcpy(jid, k + 2, jl); jid[jl] = '\0';
    wa_chat_msg_t m;
    if (store_unpack_msg(jid, v, vl, &m) == 0 && store_ensure_msgs_locked(g_msg_count + 1) == 0)
        g_msgs[g_msg_count++] = m;
}

static void migrate_legacy_blob(void) {
    void *raw = NULL; size_t rlen = 0;
    if (kv_get_alloc("store", &raw, &rlen) != 0) return;
    if (rlen >= 2 && ((const uint8_t *)raw)[0] == 0x78) {
        uLongf ulen = sizeof(store_hdr_t) + STORE_MAX_CONTACTS * sizeof(wa_contact_t) + STORE_MAX_MSGS * sizeof(wa_chat_msg_t);
        uint8_t *ubuf = malloc(ulen);
        if (ubuf && uncompress(ubuf, &ulen, raw, (uLong)rlen) == Z_OK) { free(raw); raw = ubuf; rlen = (size_t)ulen; }
        else free(ubuf);
    }
    const uint8_t *b = raw; store_hdr_t hdr = {0};
    if (rlen >= sizeof(hdr)) memcpy(&hdr, b, sizeof(hdr));
    int ok = rlen >= sizeof(hdr) && hdr.magic == STORE_BIN_MAGIC &&
             hdr.contact_count <= STORE_MAX_CONTACTS && hdr.msg_count <= STORE_MAX_MSGS;
    size_t cbytes = hdr.contact_count * sizeof(wa_contact_t);
    int is_v7 = ok && hdr.version == STORE_BIN_VERSION && rlen == sizeof(hdr) + cbytes + hdr.msg_count * sizeof(wa_chat_msg_t);
    int is_v6 = ok && hdr.version == 6U && rlen == sizeof(hdr) + cbytes + hdr.msg_count * sizeof(msg_v6_t);
    if (is_v7 || is_v6) {
        const wa_contact_t *cs = (const wa_contact_t *)(b + sizeof(hdr));
        for (size_t i = 0; i < hdr.contact_count; ++i) store_put_contact_kv(&cs[i]);
        for (size_t i = 0; i < hdr.msg_count; ++i) {
            wa_chat_msg_t m = {0};
            if (is_v7) memcpy(&m, b + sizeof(hdr) + cbytes + i * sizeof(wa_chat_msg_t), sizeof(m));
            else {
                const msg_v6_t *o = (const msg_v6_t *)(b + sizeof(hdr) + cbytes) + i;
                memcpy(m.jid, o->jid, sizeof(o->jid)); memcpy(m.id, o->id, sizeof(o->id));
                m.from_me = o->from_me; m.status = o->status; m.ts = o->ts;
                snprintf(m.text, sizeof(m.text), "%s", o->text);
                memcpy(m.media_path, o->media_path, sizeof(o->media_path)); memcpy(m.reaction, o->reaction, sizeof(o->reaction));
                memcpy(m.quoted, o->quoted, sizeof(o->quoted)); memcpy(m.sender, o->sender, sizeof(o->sender));
            }
            store_put_msg_kv(&m);
        }
    }
    kv_del("store"); free(raw);
}

void store_init(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = g_msg_count = 0;
    migrate_legacy_blob();
    kv_scan_prefix("c:", load_c_cb, NULL);
    kv_scan_prefix("m:", load_m_cb, NULL);
    pthread_mutex_unlock(&g_store_mu);
}
