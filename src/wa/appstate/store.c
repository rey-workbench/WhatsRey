#include "wa/internal.h"
#include "proto/protobuf/pb.h"
#include "store/store.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AS_MAX_KEYS 32

typedef struct { uint8_t id[16]; size_t id_len; uint8_t data[32]; } as_key_t;

static struct { size_t count; as_key_t keys[AS_MAX_KEYS]; } g_as_keys = {0};
static int g_as_loaded = 0;

static void as_load_keys(void) {
    if (g_as_loaded) return;
    g_as_loaded = 1;
    if (kv_get("appstate_keys", &g_as_keys, sizeof(g_as_keys), NULL) != 0 || g_as_keys.count > AS_MAX_KEYS)
        memset(&g_as_keys, 0, sizeof(g_as_keys));
}

void as_save_keys(void) {
    kv_put("appstate_keys", &g_as_keys, sizeof(g_as_keys));
}

size_t as_key_count(void) { as_load_keys(); return g_as_keys.count; }

const uint8_t *as_find_key(const uint8_t *id, size_t id_len) {
    as_load_keys();
    for (size_t i = 0; i < g_as_keys.count; ++i)
        if (g_as_keys.keys[i].id_len == id_len && memcmp(g_as_keys.keys[i].id, id, id_len) == 0)
            return g_as_keys.keys[i].data;
    return NULL;
}

const uint8_t *as_latest_key(const uint8_t **id_out, size_t *id_len_out) {
    as_load_keys();
    if (g_as_keys.count == 0) return NULL;
    const as_key_t *k = &g_as_keys.keys[g_as_keys.count - 1];
    if (id_out) *id_out = k->id;
    if (id_len_out) *id_len_out = k->id_len;
    return k->data;
}

int as_put_key(const uint8_t *id, size_t id_len, const uint8_t data[32]) {
    as_load_keys();
    size_t slot = g_as_keys.count;
    for (size_t i = 0; i < g_as_keys.count; ++i)
        if (g_as_keys.keys[i].id_len == id_len && memcmp(g_as_keys.keys[i].id, id, id_len) == 0) { slot = i; break; }
    if (slot >= AS_MAX_KEYS) return 0;
    memcpy(g_as_keys.keys[slot].id, id, id_len);
    g_as_keys.keys[slot].id_len = id_len;
    memcpy(g_as_keys.keys[slot].data, data, 32);
    if (slot == g_as_keys.count) g_as_keys.count++;
    return 1;
}

int as_encrypt_rec(const char *idx, const uint8_t *pt, size_t pt_len, pb_buf_t *rec) {
    const uint8_t *kid = NULL; size_t kl = 0; const uint8_t *kdata = as_latest_key(&kid, &kl);
    if (!kdata) return -1;
    uint8_t okm[96], iv[16], imac[32], vmac[32], *ct = malloc(pt_len + 64);
    if (!ct || signal_hkdf_info(NULL, 0, kdata, 32, "WhatsApp Mutation Keys", okm, 96) != 0 || RAND_bytes(iv, 16) != 1) { free(ct); return -1; }
    memcpy(ct, iv, 16);
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new(); int l1 = 0, l2 = 0;
    int ok = c && EVP_EncryptInit_ex(c, EVP_aes_256_cbc(), NULL, okm + 32, iv) == 1 && EVP_EncryptUpdate(c, ct + 16, &l1, pt, (int)pt_len) == 1 && EVP_EncryptFinal_ex(c, ct + 16 + l1, &l2) == 1;
    EVP_CIPHER_CTX_free(c);
    if (!ok) { free(ct); return -1; }
    unsigned int ml = 32;
    HMAC(EVP_sha256(), okm, 32, (const uint8_t *)idx, strlen(idx), imac, &ml);
    HMAC(EVP_sha256(), okm + 64, 32, ct, 16 + (size_t)(l1 + l2), vmac, &ml);
    memcpy(ct + 16 + l1 + l2, vmac, 32);
    pb_buf_t iw, vw, kw; pb_buf_init(&iw); pb_buf_init(&vw); pb_buf_init(&kw);
    pb_write_bytes(&iw, 1, imac, 32); pb_write_bytes(&vw, 1, ct, (size_t)(16 + l1 + l2 + 32)); pb_write_bytes(&kw, 1, kid, kl);
    pb_write_bytes(rec, 1, iw.data, iw.len); pb_write_bytes(rec, 2, vw.data, vw.len); pb_write_bytes(rec, 3, kw.data, kw.len);
    pb_buf_free(&iw); pb_buf_free(&vw); pb_buf_free(&kw); free(ct); OPENSSL_cleanse(okm, sizeof(okm));
    return 0;
}
