#include "store/internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
typedef struct { uint32_t magic, version, contact_count, msg_count; } store_hdr_t;

pthread_mutex_t g_store_mu = PTHREAD_MUTEX_INITIALIZER;
int g_batch_depth = 0, g_dirty = 0;
wa_contact_t *g_contacts = NULL;
size_t g_contact_count = 0, g_contact_cap = 0, g_msg_count = 0, g_msg_cap = 0;
wa_chat_msg_t *g_msgs = NULL;

void store_jid_path(const char *prefix, const char *jid, const char *ext, char *out, size_t cap) {
    char fname[192];
    size_t pos = (size_t)snprintf(fname, sizeof(fname), "%s", prefix);
    for (size_t i = 0; jid[i] && pos + 8 < sizeof(fname); ++i) {
        char c = jid[i];
        fname[pos++] = (c == '@' || c == ':' || c == '/' || c == '\\') ? '_' : c;
    }
    snprintf(fname + pos, sizeof(fname) - pos, "%s", ext);
    store_path(fname, out, cap);
}

void store_save_locked(void) {
    if (g_batch_depth > 0) { g_dirty = 1; return; }
    store_hdr_t hdr = {STORE_BIN_MAGIC, STORE_BIN_VERSION, (uint32_t)g_contact_count, (uint32_t)g_msg_count};
    size_t csz = g_contact_count * sizeof(wa_contact_t), msz = g_msg_count * sizeof(wa_chat_msg_t), tot = sizeof(hdr) + csz + msz;
    uint8_t *buf = malloc(tot);
    if (!buf) return;
    memcpy(buf, &hdr, sizeof(hdr));
    if (csz) memcpy(buf + sizeof(hdr), g_contacts, csz);
    if (msz) memcpy(buf + sizeof(hdr) + csz, g_msgs, msz);
    uLongf zlen = compressBound((uLong)tot);
    uint8_t *zbuf = malloc(zlen);
    if (zbuf && compress2(zbuf, &zlen, buf, (uLong)tot, Z_BEST_SPEED) == Z_OK && zlen < tot)
        kv_put("store", zbuf, (size_t)zlen);
    else kv_put("store", buf, tot);
    free(zbuf); free(buf); g_dirty = 0;
}

void store_init(void) {
    pthread_mutex_lock(&g_store_mu);
    g_contact_count = g_msg_count = 0;
    void *raw = NULL; size_t rlen = 0;
    if (kv_get_alloc("store", &raw, &rlen) == 0) {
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
        if (ok && hdr.version == STORE_BIN_VERSION &&
            rlen == sizeof(hdr) + hdr.contact_count * sizeof(wa_contact_t) + hdr.msg_count * sizeof(wa_chat_msg_t)) {
            if (hdr.contact_count && store_ensure_contacts_locked(hdr.contact_count) == 0) {
                memcpy(g_contacts, b + sizeof(hdr), hdr.contact_count * sizeof(wa_contact_t));
                g_contact_count = hdr.contact_count;
            }
            if (hdr.msg_count && store_ensure_msgs_locked(hdr.msg_count) == 0) {
                memcpy(g_msgs, b + sizeof(hdr) + hdr.contact_count * sizeof(wa_contact_t), hdr.msg_count * sizeof(wa_chat_msg_t));
                g_msg_count = hdr.msg_count;
            }
        } else if (!ok) kv_del("store");
        free(raw);
    }
    pthread_mutex_unlock(&g_store_mu);
}
