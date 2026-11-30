#include "noise_internal.h"

#include <openssl/evp.h>
#include <string.h>

static void make_iv(uint64_t counter, uint8_t iv[12]) {
    memset(iv, 0, 4);
    for (int i = 0; i < 8; ++i) iv[4 + i] = (uint8_t)((counter >> ((7 - i) * 8)) & 0xFF);
}

int noise_aes_gcm_encrypt(const uint8_t key[32], uint64_t counter,
                          const uint8_t *aad, size_t aad_len,
                          const uint8_t *pt, size_t pt_len,
                          uint8_t *ct_out) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return -1;
    uint8_t iv[12];
    make_iv(counter, iv);

    int outl = 0, finl = 0, rc = -1;
    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL) != 1) goto done;
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) != 1) goto done;
    if (EVP_EncryptInit_ex(ctx, NULL, NULL, key, iv) != 1) goto done;
    if (aad && aad_len > 0 && EVP_EncryptUpdate(ctx, NULL, &outl, aad, (int)aad_len) != 1) goto done;
    if (pt_len > 0 && EVP_EncryptUpdate(ctx, ct_out, &outl, pt, (int)pt_len) != 1) goto done;
    if (EVP_EncryptFinal_ex(ctx, ct_out + outl, &finl) != 1) goto done;
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, ct_out + outl + finl) != 1) goto done;
    rc = 0;
done:
    EVP_CIPHER_CTX_free(ctx);
    return rc;
}

int noise_aes_gcm_decrypt(const uint8_t key[32], uint64_t counter,
                          const uint8_t *aad, size_t aad_len,
                          const uint8_t *ct, size_t ct_len,
                          uint8_t *pt_out) {
    if (ct_len < 16) return -1;
    size_t data_len = ct_len - 16;
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return -1;
    uint8_t iv[12];
    make_iv(counter, iv);

    int outl = 0, finl = 0, rc = -1;
    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), NULL, NULL, NULL) != 1) goto done;
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) != 1) goto done;
    if (EVP_DecryptInit_ex(ctx, NULL, NULL, key, iv) != 1) goto done;
    if (aad && aad_len > 0 && EVP_DecryptUpdate(ctx, NULL, &outl, aad, (int)aad_len) != 1) goto done;
    if (data_len > 0 && EVP_DecryptUpdate(ctx, pt_out, &outl, ct, (int)data_len) != 1) goto done;
    if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, (void *)(ct + data_len)) != 1) goto done;
    if (EVP_DecryptFinal_ex(ctx, pt_out + outl, &finl) != 1) goto done;
    rc = 0;
done:
    EVP_CIPHER_CTX_free(ctx);
    return rc;
}
