#include "noise_internal.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <string.h>

void noise_sha256_raw(const uint8_t *data, size_t len, uint8_t out[32]) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    unsigned int olen = 0;
    EVP_DigestInit_ex(ctx, EVP_sha256(), NULL);
    EVP_DigestUpdate(ctx, data, len);
    EVP_DigestFinal_ex(ctx, out, &olen);
    EVP_MD_CTX_free(ctx);
}

void noise_sha512_raw(const uint8_t *data, size_t len, uint8_t out[64]) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    unsigned int olen = 0;
    EVP_DigestInit_ex(ctx, EVP_sha512(), NULL);
    EVP_DigestUpdate(ctx, data, len);
    EVP_DigestFinal_ex(ctx, out, &olen);
    EVP_MD_CTX_free(ctx);
}

int noise_x25519_keygen(noise_keypair_t *kp) {
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, NULL);
    EVP_PKEY *pkey = NULL;
    if (!pctx) return -1;
    if (EVP_PKEY_keygen_init(pctx) <= 0 || EVP_PKEY_keygen(pctx, &pkey) <= 0) {
        EVP_PKEY_CTX_free(pctx);
        return -1;
    }
    size_t plen = 32, slen = 32;
    int rc = (EVP_PKEY_get_raw_public_key(pkey, kp->pub, &plen) == 1 &&
              EVP_PKEY_get_raw_private_key(pkey, kp->priv, &slen) == 1 &&
              plen == 32 && slen == 32) ? 0 : -1;
    EVP_PKEY_free(pkey);
    EVP_PKEY_CTX_free(pctx);
    return rc;
}

int noise_x25519_dh(const uint8_t priv[32], const uint8_t pub[32], uint8_t shared[32]) {
    EVP_PKEY *pkey = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, priv, 32);
    EVP_PKEY *peer = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, pub, 32);
    EVP_PKEY_CTX *ctx = pkey ? EVP_PKEY_CTX_new(pkey, NULL) : NULL;
    size_t slen = 32;
    int rc = -1;
    if (pkey && peer && ctx &&
        EVP_PKEY_derive_init(ctx) > 0 &&
        EVP_PKEY_derive_set_peer(ctx, peer) > 0 &&
        EVP_PKEY_derive(ctx, shared, &slen) > 0 && slen == 32) rc = 0;
    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(peer);
    EVP_PKEY_free(pkey);
    return rc;
}

int noise_hkdf_sha256(const uint8_t *salt, size_t salt_len,
                      const uint8_t *ikm, size_t ikm_len,
                      uint8_t *okm, size_t okm_len) {
    uint8_t prk[32], zero_salt[32] = {0}, t[32], counter = 1;
    unsigned int prk_len = 0;
    if (!salt || salt_len == 0) { salt = zero_salt; salt_len = 32; }
    if (!HMAC(EVP_sha256(), salt, (int)salt_len, ikm, ikm_len, prk, &prk_len)) return -1;

    size_t t_len = 0, pos = 0;
    while (pos < okm_len) {
        uint8_t buf[33];
        memcpy(buf, t, t_len);
        buf[t_len] = counter++;
        unsigned int olen = 0;
        if (!HMAC(EVP_sha256(), prk, (int)prk_len, buf, t_len + 1, t, &olen)) return -1;
        t_len = olen;
        size_t take = (okm_len - pos < t_len) ? (okm_len - pos) : t_len;
        memcpy(okm + pos, t, take);
        pos += take;
    }
    return 0;
}
