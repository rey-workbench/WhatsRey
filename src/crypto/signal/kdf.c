#include "internal.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <stdlib.h>
#include <string.h>

void sig_strip_05(const uint8_t *in, size_t len, uint8_t out[32]) {
    if (len == 33 && in[0] == 0x05) memcpy(out, in + 1, 32);
    else if (len >= 32) memcpy(out, in, 32);
    else memset(out, 0, 32);
}

int sig_hmac_sha256_v(const uint8_t *key, size_t klen, const uint8_t *const *parts,
                      const size_t *lens, size_t nparts, uint8_t out[32]) {
    EVP_PKEY *pk = EVP_PKEY_new_raw_private_key(EVP_PKEY_HMAC, NULL, key, klen);
    EVP_MD_CTX *md = EVP_MD_CTX_new();
    size_t olen = 32;
    int ok = pk && md && EVP_DigestSignInit(md, NULL, EVP_sha256(), NULL, pk) == 1;
    for (size_t i = 0; ok && i < nparts; ++i)
        if (lens[i] > 0) ok = (EVP_DigestSignUpdate(md, parts[i], lens[i]) == 1);
    if (ok) ok = (EVP_DigestSignFinal(md, out, &olen) == 1);
    EVP_MD_CTX_free(md);
    EVP_PKEY_free(pk);
    return ok ? 0 : -1;
}

int signal_hkdf_info(const uint8_t *salt, size_t salt_len,
                     const uint8_t *ikm, size_t ikm_len,
                     const char *info, uint8_t *okm, size_t okm_len) {
    uint8_t zero_salt[32] = {0}, prk[32], t[32], ctr = 1;
    if (!salt || salt_len == 0) { salt = zero_salt; salt_len = 32; }
    unsigned int prk_len = 0;
    if (!HMAC(EVP_sha256(), salt, (int)salt_len, ikm, ikm_len, prk, &prk_len)) return -1;

    size_t info_len = info ? strlen(info) : 0, t_len = 0, pos = 0;
    while (pos < okm_len) {
        uint8_t c = ctr++;
        const uint8_t *pts[3] = {t, (const uint8_t *)info, &c};
        size_t lns[3] = {t_len, info_len, 1};
        if (sig_hmac_sha256_v(prk, prk_len, pts, lns, 3, t) != 0) return -1;
        t_len = 32;
        size_t take = (okm_len - pos < 32) ? (okm_len - pos) : 32;
        memcpy(okm + pos, t, take);
        pos += take;
    }
    return 0;
}

int sig_chain_step(uint8_t chain_key[32], uint8_t cipher_key[32],
                   uint8_t mac_key[32], uint8_t iv[16]) {
    uint8_t msg_seed[32], next_ck[32], okm[80], c1 = 0x01, c2 = 0x02;
    unsigned int olen = 0;
    if (!HMAC(EVP_sha256(), chain_key, 32, &c1, 1, msg_seed, &olen)) return -1;
    if (!HMAC(EVP_sha256(), chain_key, 32, &c2, 1, next_ck, &olen)) return -1;
    memcpy(chain_key, next_ck, 32);
    if (signal_hkdf_info(NULL, 0, msg_seed, 32, "WhisperMessageKeys", okm, sizeof(okm)) != 0)
        return -1;
    memcpy(cipher_key, okm, 32);
    memcpy(mac_key, okm + 32, 32);
    memcpy(iv, okm + 64, 16);
    return 0;
}

void sig_compute_mac(const uint8_t mac_key[32], const uint8_t sender_id[32],
                     const uint8_t recv_id[32], const uint8_t *ver_and_proto,
                     size_t len, uint8_t mac8[8]) {
    uint8_t pfx[66], full[32];
    pfx[0] = 0x05; memcpy(pfx + 1, sender_id, 32);
    pfx[33] = 0x05; memcpy(pfx + 34, recv_id, 32);
    const uint8_t *pts[2] = {pfx, ver_and_proto};
    size_t lns[2] = {66, len};
    if (sig_hmac_sha256_v(mac_key, 32, pts, lns, 2, full) == 0) memcpy(mac8, full, 8);
    else memset(mac8, 0, 8);
}
