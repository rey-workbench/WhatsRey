#include "noise_internal.h"

#include <openssl/rand.h>
#include <stdlib.h>
#include <string.h>

int noise_xeddsa_ed_pubkey(const uint8_t priv[32], uint8_t ed_pub[32]) {
    BN_CTX *ctx = BN_CTX_new();
    BIGNUM *p, *q, *d2, *k = BN_new();
    ed_init_params(&p, &q, &d2, ctx);

    uint8_t clamped[32];
    memcpy(clamped, priv, 32);
    clamped[0] &= 248; clamped[31] &= 127; clamped[31] |= 64;
    ed_bn_from_le(k, clamped, 32);

    ed_pt_t E;
    ed_pt_init(&E);
    ed_scalarmult(&E, k, p, d2, ctx);
    ed_encode_point(&E, p, ctx, ed_pub);
    ed_pub[31] &= 0x7F;

    ed_pt_free(&E);
    BN_free(k); BN_free(p); BN_free(q); BN_free(d2); BN_CTX_free(ctx);
    return 0;
}

int noise_xeddsa_sign(const uint8_t priv[32], const uint8_t *msg, size_t msg_len, uint8_t sig[64]) {
    BN_CTX *ctx = BN_CTX_new();
    BIGNUM *p, *q, *d2, *k = BN_new(), *a = BN_new(), *r = NULL, *h = NULL, *s = NULL, *ha = NULL;
    ed_init_params(&p, &q, &d2, ctx);
    ed_pt_t E, R;
    ed_pt_init(&E); ed_pt_init(&R);
    int rc = -1;

    uint8_t clamped[32], A_bytes[32], a_le[32], Z[64], r_hash[64], R_bytes[32], h_hash[64];
    memcpy(clamped, priv, 32);
    clamped[0] &= 248; clamped[31] &= 127; clamped[31] |= 64;
    ed_bn_from_le(k, clamped, 32);
    ed_scalarmult(&E, k, p, d2, ctx);
    ed_encode_point(&E, p, ctx, A_bytes);
    BN_mod(a, k, q, ctx);
    if (A_bytes[31] & 0x80) { BN_mod_sub(a, q, a, q, ctx); A_bytes[31] &= 0x7F; }
    ed_bn_to_le(a, a_le, 32);
    if (RAND_bytes(Z, sizeof(Z)) != 1) goto done;

    uint8_t *h1 = malloc(128 + msg_len);
    if (!h1) goto done;
    h1[0] = 0xFE; memset(h1 + 1, 0xFF, 31);
    memcpy(h1 + 32, a_le, 32);
    memcpy(h1 + 64, msg, msg_len);
    memcpy(h1 + 64 + msg_len, Z, 64);
    noise_sha512_raw(h1, 128 + msg_len, r_hash);
    free(h1);

    r = BN_new();
    ed_bn_from_le(r, r_hash, 64);
    BN_mod(r, r, q, ctx);
    ed_scalarmult(&R, r, p, d2, ctx);
    ed_encode_point(&R, p, ctx, R_bytes);

    uint8_t *h2 = malloc(64 + msg_len);
    if (!h2) goto done;
    memcpy(h2, R_bytes, 32);
    memcpy(h2 + 32, A_bytes, 32);
    memcpy(h2 + 64, msg, msg_len);
    noise_sha512_raw(h2, 64 + msg_len, h_hash);
    free(h2);

    h = BN_new(); s = BN_new(); ha = BN_new();
    ed_bn_from_le(h, h_hash, 64);
    BN_mod(h, h, q, ctx);
    BN_mod_mul(ha, h, a, q, ctx);
    BN_mod_add(s, r, ha, q, ctx);
    memcpy(sig, R_bytes, 32);
    ed_bn_to_le(s, sig + 32, 32);
    rc = 0;

done:
    ed_pt_free(&R); ed_pt_free(&E);
    BN_free(h); BN_free(s); BN_free(ha); BN_free(r); BN_free(k); BN_free(a);
    BN_free(p); BN_free(q); BN_free(d2); BN_CTX_free(ctx);
    return rc;
}
