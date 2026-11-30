#include "internal.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <stdlib.h>
#include <string.h>

static int sha256_buf(const uint8_t *data, size_t len, uint8_t out[32]) {
    unsigned int olen = 0;
    return EVP_Digest(data, len, out, &olen, EVP_sha256(), NULL) == 1 ? 0 : -1;
}

int signal_encrypt_media(const uint8_t *plain, size_t plain_len,
                         const char *hkdf_info, wa_media_enc_t *out) {
    if (!plain || plain_len == 0 || !hkdf_info || !out) return -1;
    memset(out, 0, sizeof(*out));
    out->plain_len = plain_len;

    if (RAND_bytes(out->media_key, 32) != 1 || sha256_buf(plain, plain_len, out->file_sha256) != 0)
        return -1;

    uint8_t okm[112];
    if (signal_hkdf_info(NULL, 0, out->media_key, 32, hkdf_info, okm, sizeof(okm)) != 0)
        return -1;
    const uint8_t *iv = okm, *cipher_key = okm + 16, *mac_key = okm + 48;

    uint8_t *ct = NULL;
    size_t ct_len = 0;
    if (sig_aes_cbc_encrypt(cipher_key, iv, plain, plain_len, &ct, &ct_len) != 0) return -1;

    uint8_t *mac_in = malloc(16 + ct_len), mac[32];
    if (!mac_in) { free(ct); return -1; }
    memcpy(mac_in, iv, 16);
    memcpy(mac_in + 16, ct, ct_len);
    unsigned int mlen = 0;
    int ok = HMAC(EVP_sha256(), mac_key, 32, mac_in, 16 + ct_len, mac, &mlen) != NULL;
    free(mac_in);
    if (!ok) { free(ct); return -1; }

    uint8_t *blob = malloc(ct_len + 10);
    if (!blob) { free(ct); return -1; }
    memcpy(blob, ct, ct_len);
    memcpy(blob + ct_len, mac, 10);
    free(ct);

    if (sha256_buf(blob, ct_len + 10, out->file_enc_sha256) != 0) { free(blob); return -1; }
    out->enc_data = blob;
    out->enc_len = ct_len + 10;
    return 0;
}
