#include "sig_internal.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <stdlib.h>
#include <string.h>

int sig_aes_cbc_encrypt(const uint8_t key[32], const uint8_t iv[16],
                        const uint8_t *pt, size_t pt_len,
                        uint8_t **ct_out, size_t *ct_len) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return -1;
    uint8_t *ct = malloc(pt_len + 32);
    if (!ct) { EVP_CIPHER_CTX_free(ctx); return -1; }
    int outl = 0, finl = 0, rc = -1;
    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), NULL, key, iv) == 1 &&
        EVP_EncryptUpdate(ctx, ct, &outl, pt, (int)pt_len) == 1 &&
        EVP_EncryptFinal_ex(ctx, ct + outl, &finl) == 1) {
        *ct_out = ct;
        *ct_len = (size_t)(outl + finl);
        rc = 0;
    } else free(ct);
    EVP_CIPHER_CTX_free(ctx);
    return rc;
}

int signal_aes_cbc_decrypt(const uint8_t key[32], const uint8_t iv[16],
                           const uint8_t *ct, size_t ct_len,
                           uint8_t **pt_out, size_t *pt_len) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return -1;
    uint8_t *pt = malloc(ct_len + 16);
    if (!pt) { EVP_CIPHER_CTX_free(ctx); return -1; }
    int outl = 0, finl = 0, rc = -1;
    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_cbc(), NULL, key, iv) == 1 &&
        EVP_DecryptUpdate(ctx, pt, &outl, ct, (int)ct_len) == 1 &&
        EVP_DecryptFinal_ex(ctx, pt + outl, &finl) == 1) {
        *pt_out = pt;
        *pt_len = (size_t)(outl + finl);
        rc = 0;
    } else free(pt);
    EVP_CIPHER_CTX_free(ctx);
    return rc;
}

int signal_decrypt_media(const uint8_t *enc, size_t enc_len, const uint8_t media_key[32],
                         const char *info, uint8_t **pt_out, size_t *pt_len) {
    if (!enc || enc_len <= 10 || !media_key || !info) return -1;
    uint8_t okm[112], mac[32];
    if (signal_hkdf_info(NULL, 0, media_key, 32, info, okm, sizeof(okm)) != 0) return -1;
    const uint8_t *iv = okm, *cipher_key = okm + 16, *mac_key = okm + 48;

    size_t ct_len = enc_len - 10;
    uint8_t *mac_buf = malloc(16 + ct_len);
    if (!mac_buf) return -1;
    memcpy(mac_buf, iv, 16);
    memcpy(mac_buf + 16, enc, ct_len);
    unsigned int mlen = 0;
    int ok = HMAC(EVP_sha256(), mac_key, 32, mac_buf, 16 + ct_len, mac, &mlen) != NULL;
    free(mac_buf);
    if (!ok || CRYPTO_memcmp(mac, enc + ct_len, 10) != 0) return -1;

    return signal_aes_cbc_decrypt(cipher_key, iv, enc, ct_len, pt_out, pt_len);
}
