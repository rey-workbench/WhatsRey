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

static void detect_img_dim(const uint8_t *b, size_t n, uint32_t *w, uint32_t *h) {
    if (n >= 24 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') {
        *w = ((uint32_t)b[16] << 24) | ((uint32_t)b[17] << 16) | ((uint32_t)b[18] << 8) | b[19];
        *h = ((uint32_t)b[20] << 24) | ((uint32_t)b[21] << 16) | ((uint32_t)b[22] << 8) | b[23];
    } else if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8) {
        for (size_t i = 2; i + 9 < n;) {
            if (b[i] != 0xFF) { i++; continue; }
            uint8_t m = b[i + 1];
            if (m == 0xC0 || m == 0xC2) { *h = ((uint32_t)b[i + 5] << 8) | b[i + 6]; *w = ((uint32_t)b[i + 7] << 8) | b[i + 8]; return; }
            size_t sl = ((size_t)b[i + 2] << 8) | b[i + 3];
            if (sl < 2) break;
            i += 2 + sl;
        }
    }
}

int signal_encrypt_media(const uint8_t *plain, size_t plain_len,
                         const char *hkdf_info, wa_media_enc_t *out) {
    if (!plain || plain_len == 0 || !hkdf_info || !out) return -1;
    memset(out, 0, sizeof(*out));
    out->plain_len = plain_len;
    detect_img_dim(plain, plain_len, &out->width, &out->height);

    if (RAND_bytes(out->media_key, 32) != 1 || sha256_buf(plain, plain_len, out->file_sha256) != 0)
        return -1;

    uint8_t okm[112];
    if (signal_hkdf_info(NULL, 0, out->media_key, 32, hkdf_info, okm, sizeof(okm)) != 0)
        return -1;
    const uint8_t *iv = okm, *cipher_key = okm + 16, *mac_key = okm + 48;

    uint8_t *ct = NULL, mac[32];
    size_t ct_len = 0;
    if (sig_aes_cbc_encrypt(cipher_key, iv, plain, plain_len, &ct, &ct_len) != 0) return -1;

    const uint8_t *pts[2] = {iv, ct};
    size_t lns[2] = {16, ct_len};
    if (sig_hmac_sha256_v(mac_key, 32, pts, lns, 2, mac) != 0) { free(ct); return -1; }
    memcpy(ct + ct_len, mac, 10);

    if (sha256_buf(ct, ct_len + 10, out->file_enc_sha256) != 0) { free(ct); return -1; }
    out->enc_data = ct;
    out->enc_len = ct_len + 10;
    return 0;
}
