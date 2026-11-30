#include "internal.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <stdlib.h>
#include <string.h>

const uint8_t NOISE_WA_MAGIC[4] = {'W', 'A', 6, 3};

void noise_init(noise_ctx_t *ctx) {
    memset(ctx, 0, sizeof(*ctx));
    const char *proto = "Noise_XX_25519_AESGCM_SHA256";
    memcpy(ctx->hash, proto, strlen(proto));
    memcpy(ctx->salt, ctx->hash, 32);
    memcpy(ctx->enc_key, ctx->hash, 32);
    memcpy(ctx->dec_key, ctx->hash, 32);
    noise_authenticate(ctx, NOISE_WA_MAGIC, sizeof(NOISE_WA_MAGIC));
}

void noise_authenticate(noise_ctx_t *ctx, const uint8_t *data, size_t len) {
    EVP_MD_CTX *md = EVP_MD_CTX_new();
    unsigned int olen = 0;
    if (!md) return;
    if (EVP_DigestInit_ex(md, EVP_sha256(), NULL) == 1 &&
        EVP_DigestUpdate(md, ctx->hash, 32) == 1 &&
        (len == 0 || EVP_DigestUpdate(md, data, len) == 1))
        EVP_DigestFinal_ex(md, ctx->hash, &olen);
    EVP_MD_CTX_free(md);
}

int noise_mix_key(noise_ctx_t *ctx, const uint8_t *ikm, size_t ikm_len) {
    uint8_t okm[64];
    if (noise_hkdf_sha256(ctx->salt, 32, ikm, ikm_len, okm, 64) != 0) return -1;
    memcpy(ctx->salt, okm, 32);
    memcpy(ctx->enc_key, okm + 32, 32);
    memcpy(ctx->dec_key, okm + 32, 32);
    ctx->write_counter = ctx->read_counter = 0;
    return 0;
}

int noise_encrypt_and_hash(noise_ctx_t *ctx, const uint8_t *pt, size_t pt_len, uint8_t *out) {
    uint64_t ctr = ctx->write_counter++;
    ctx->read_counter = ctx->write_counter;
    if (noise_aes_gcm_encrypt(ctx->enc_key, ctr, ctx->hash, 32, pt, pt_len, out) != 0) return -1;
    noise_authenticate(ctx, out, pt_len + 16);
    return 0;
}

int noise_decrypt_and_hash(noise_ctx_t *ctx, const uint8_t *ct, size_t ct_len, uint8_t *out) {
    if (ct_len < 16) return -1;
    uint64_t ctr = ctx->read_counter++;
    ctx->write_counter = ctx->read_counter;
    if (noise_aes_gcm_decrypt(ctx->dec_key, ctr, ctx->hash, 32, ct, ct_len, out) != 0) return -1;
    noise_authenticate(ctx, ct, ct_len);
    return 0;
}

int noise_finish_init(noise_ctx_t *ctx) {
    uint8_t okm[64];
    if (noise_hkdf_sha256(ctx->salt, 32, (const uint8_t *)"", 0, okm, 64) != 0) return -1;
    memcpy(ctx->enc_key, okm, 32);
    memcpy(ctx->dec_key, okm + 32, 32);
    ctx->write_counter = ctx->read_counter = 0;
    ctx->split = 1;
    return 0;
}

void noise_free(noise_ctx_t *ctx) {
    free(ctx->in_buf);
    OPENSSL_cleanse(ctx, sizeof(*ctx));
}
