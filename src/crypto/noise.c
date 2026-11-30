#include "noise.h"
#include "proto/pb.h"

#include <openssl/bn.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <stdlib.h>
#include <string.h>

static const uint8_t WA_MAGIC[4] = {'W', 'A', 6, 3};

static void sha256_raw(const uint8_t *data, size_t len, uint8_t out[32]) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    unsigned int olen = 0;
    EVP_DigestInit_ex(ctx, EVP_sha256(), NULL);
    EVP_DigestUpdate(ctx, data, len);
    EVP_DigestFinal_ex(ctx, out, &olen);
    EVP_MD_CTX_free(ctx);
}

static void make_iv(uint64_t counter, uint8_t iv[12]) {
    memset(iv, 0, 4);
    for (int i = 0; i < 8; ++i) {
        iv[4 + i] = (uint8_t)((counter >> ((7 - i) * 8)) & 0xFF);
    }
}

static void sha512_raw(const uint8_t *data, size_t len, uint8_t out[64]) {
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    unsigned int olen = 0;
    EVP_DigestInit_ex(ctx, EVP_sha512(), NULL);
    EVP_DigestUpdate(ctx, data, len);
    EVP_DigestFinal_ex(ctx, out, &olen);
    EVP_MD_CTX_free(ctx);
}

typedef struct {
    BIGNUM *x, *y, *z, *t;
} ed_pt_t;

static void ed_pt_init(ed_pt_t *p) {
    p->x = BN_new(); p->y = BN_new(); p->z = BN_new(); p->t = BN_new();
}

static void ed_pt_free(ed_pt_t *p) {
    BN_free(p->x); BN_free(p->y); BN_free(p->z); BN_free(p->t);
}

static void ed_bn_from_le(BIGNUM *out, const uint8_t *le, size_t len) {
    uint8_t be[64];
    for (size_t i = 0; i < len; ++i) be[i] = le[len - 1 - i];
    BN_bin2bn(be, (int)len, out);
}

static void ed_bn_to_le(const BIGNUM *in, uint8_t *le, size_t len) {
    uint8_t be[64] = {0};
    int n = BN_num_bytes(in);
    if (n > 0 && (size_t)n <= len) BN_bn2bin(in, be + (len - (size_t)n));
    for (size_t i = 0; i < len; ++i) le[i] = be[len - 1 - i];
}

static void ed_add(ed_pt_t *r, const ed_pt_t *a, const ed_pt_t *b,
                   const BIGNUM *p, const BIGNUM *d2, BN_CTX *ctx) {
    BIGNUM *A = BN_new(), *B = BN_new(), *C = BN_new(), *D = BN_new();
    BIGNUM *E = BN_new(), *F = BN_new(), *G = BN_new(), *H = BN_new(), *tmp = BN_new();

    BN_mod_sub(A, a->y, a->x, p, ctx);
    BN_mod_sub(tmp, b->y, b->x, p, ctx);
    BN_mod_mul(A, A, tmp, p, ctx);

    BN_mod_add(B, a->y, a->x, p, ctx);
    BN_mod_add(tmp, b->y, b->x, p, ctx);
    BN_mod_mul(B, B, tmp, p, ctx);

    BN_mod_mul(C, a->t, b->t, p, ctx);
    BN_mod_mul(C, C, d2, p, ctx);

    BN_mod_mul(D, a->z, b->z, p, ctx);
    BN_mod_add(D, D, D, p, ctx);

    BN_mod_sub(E, B, A, p, ctx);
    BN_mod_sub(F, D, C, p, ctx);
    BN_mod_add(G, D, C, p, ctx);
    BN_mod_add(H, B, A, p, ctx);

    BN_mod_mul(r->x, E, F, p, ctx);
    BN_mod_mul(r->y, G, H, p, ctx);
    BN_mod_mul(r->t, E, H, p, ctx);
    BN_mod_mul(r->z, F, G, p, ctx);

    BN_free(A); BN_free(B); BN_free(C); BN_free(D);
    BN_free(E); BN_free(F); BN_free(G); BN_free(H); BN_free(tmp);
}

static void ed_scalarmult(ed_pt_t *out, const BIGNUM *s, const BIGNUM *p,
                          const BIGNUM *d2, BN_CTX *ctx) {
    ed_pt_t base, acc, tmp;
    ed_pt_init(&base); ed_pt_init(&acc); ed_pt_init(&tmp);

    BN_hex2bn(&base.x, "216936D3CD6E53FEC0A4E231FDD6DC5C692CC7609525A7B2C9562D608F25D51A");
    BN_hex2bn(&base.y, "6666666666666666666666666666666666666666666666666666666666666658");
    BN_one(base.z);
    BN_mod_mul(base.t, base.x, base.y, p, ctx);

    BN_zero(acc.x); BN_one(acc.y); BN_one(acc.z); BN_zero(acc.t);

    int bits = BN_num_bits(s);
    for (int i = bits - 1; i >= 0; --i) {
        ed_add(&tmp, &acc, &acc, p, d2, ctx);
        BN_copy(acc.x, tmp.x); BN_copy(acc.y, tmp.y);
        BN_copy(acc.z, tmp.z); BN_copy(acc.t, tmp.t);
        if (BN_is_bit_set(s, i)) {
            ed_add(&tmp, &acc, &base, p, d2, ctx);
            BN_copy(acc.x, tmp.x); BN_copy(acc.y, tmp.y);
            BN_copy(acc.z, tmp.z); BN_copy(acc.t, tmp.t);
        }
    }
    BN_copy(out->x, acc.x); BN_copy(out->y, acc.y);
    BN_copy(out->z, acc.z); BN_copy(out->t, acc.t);

    ed_pt_free(&base); ed_pt_free(&acc); ed_pt_free(&tmp);
}

static void ed_encode_point(const ed_pt_t *pt, const BIGNUM *p, BN_CTX *ctx, uint8_t out[32]) {
    BIGNUM *zinv = BN_new(), *x = BN_new(), *y = BN_new();
    BN_mod_inverse(zinv, pt->z, p, ctx);
    BN_mod_mul(x, pt->x, zinv, p, ctx);
    BN_mod_mul(y, pt->y, zinv, p, ctx);
    ed_bn_to_le(y, out, 32);
    if (BN_is_odd(x)) out[31] |= 0x80;
    BN_free(zinv); BN_free(x); BN_free(y);
}

static void ed_init_params(BIGNUM **p, BIGNUM **q, BIGNUM **d2, BN_CTX *ctx) {
    *p = NULL; *q = NULL; *d2 = NULL;
    BN_hex2bn(p, "7FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFED");
    BN_hex2bn(q, "1000000000000000000000000000000014DEF9DEA2F79CD65812631A5CF5D3ED");
    /* d = -121665/121666 mod p, d2 = 2*d mod p */
    BIGNUM *n121665 = BN_new(), *n121666 = BN_new(), *inv = BN_new(), *d = BN_new();
    BN_set_word(n121665, 121665);
    BN_set_word(n121666, 121666);
    BN_mod_inverse(inv, n121666, *p, ctx);
    BN_mod_mul(d, n121665, inv, *p, ctx);
    BN_mod_sub(d, *p, d, *p, ctx);
    *d2 = BN_new();
    BN_mod_add(*d2, d, d, *p, ctx);
    BN_free(n121665); BN_free(n121666); BN_free(inv); BN_free(d);
}

int noise_xeddsa_ed_pubkey(const uint8_t priv[32], uint8_t ed_pub[32]) {
    BN_CTX *ctx = BN_CTX_new();
    BIGNUM *p, *q, *d2;
    ed_init_params(&p, &q, &d2, ctx);

    uint8_t clamped[32];
    memcpy(clamped, priv, 32);
    clamped[0] &= 248; clamped[31] &= 127; clamped[31] |= 64;

    BIGNUM *k = BN_new();
    ed_bn_from_le(k, clamped, 32);
    ed_pt_t E;
    ed_pt_init(&E);
    ed_scalarmult(&E, k, p, d2, ctx);
    ed_encode_point(&E, p, ctx, ed_pub);
    ed_pub[31] &= 0x7F; /* XEdDSA forces sign bit 0 */

    ed_pt_free(&E);
    BN_free(k); BN_free(p); BN_free(q); BN_free(d2);
    BN_CTX_free(ctx);
    return 0;
}

int noise_xeddsa_sign(const uint8_t priv[32], const uint8_t *msg, size_t msg_len, uint8_t sig[64]) {
    BN_CTX *ctx = BN_CTX_new();
    BIGNUM *p, *q, *d2;
    ed_init_params(&p, &q, &d2, ctx);

    uint8_t clamped[32];
    memcpy(clamped, priv, 32);
    clamped[0] &= 248; clamped[31] &= 127; clamped[31] |= 64;

    BIGNUM *k = BN_new(), *a = BN_new();
    ed_bn_from_le(k, clamped, 32);

    ed_pt_t E;
    ed_pt_init(&E);
    ed_scalarmult(&E, k, p, d2, ctx);

    uint8_t A_bytes[32];
    ed_encode_point(&E, p, ctx, A_bytes);
    BN_mod(a, k, q, ctx);
    if (A_bytes[31] & 0x80) {
        BN_mod_sub(a, q, a, q, ctx);
        A_bytes[31] &= 0x7F;
    }

    uint8_t a_le[32], Z[64];
    ed_bn_to_le(a, a_le, 32);
    if (RAND_bytes(Z, sizeof(Z)) != 1) {
        ed_pt_free(&E); BN_free(k); BN_free(a);
        BN_free(p); BN_free(q); BN_free(d2); BN_CTX_free(ctx);
        return -1;
    }

    size_t h1_len = 32 + 32 + msg_len + 64;
    uint8_t *h1_buf = malloc(h1_len);
    if (!h1_buf) {
        ed_pt_free(&E); BN_free(k); BN_free(a);
        BN_free(p); BN_free(q); BN_free(d2); BN_CTX_free(ctx);
        return -1;
    }
    h1_buf[0] = 0xFE;
    memset(h1_buf + 1, 0xFF, 31);
    memcpy(h1_buf + 32, a_le, 32);
    memcpy(h1_buf + 64, msg, msg_len);
    memcpy(h1_buf + 64 + msg_len, Z, 64);

    uint8_t r_hash[64];
    sha512_raw(h1_buf, h1_len, r_hash);
    free(h1_buf);

    BIGNUM *r = BN_new();
    ed_bn_from_le(r, r_hash, 64);
    BN_mod(r, r, q, ctx);

    ed_pt_t R;
    ed_pt_init(&R);
    ed_scalarmult(&R, r, p, d2, ctx);
    uint8_t R_bytes[32];
    ed_encode_point(&R, p, ctx, R_bytes);

    size_t h2_len = 32 + 32 + msg_len;
    uint8_t *h2_buf = malloc(h2_len);
    if (!h2_buf) {
        ed_pt_free(&R); ed_pt_free(&E); BN_free(r); BN_free(k); BN_free(a);
        BN_free(p); BN_free(q); BN_free(d2); BN_CTX_free(ctx);
        return -1;
    }
    memcpy(h2_buf, R_bytes, 32);
    memcpy(h2_buf + 32, A_bytes, 32);
    memcpy(h2_buf + 64, msg, msg_len);

    uint8_t h_hash[64];
    sha512_raw(h2_buf, h2_len, h_hash);
    free(h2_buf);

    BIGNUM *h = BN_new(), *s = BN_new(), *ha = BN_new();
    ed_bn_from_le(h, h_hash, 64);
    BN_mod(h, h, q, ctx);
    BN_mod_mul(ha, h, a, q, ctx);
    BN_mod_add(s, r, ha, q, ctx);

    memcpy(sig, R_bytes, 32);
    ed_bn_to_le(s, sig + 32, 32);

    ed_pt_free(&R); ed_pt_free(&E);
    BN_free(h); BN_free(s); BN_free(ha); BN_free(r); BN_free(k); BN_free(a);
    BN_free(p); BN_free(q); BN_free(d2);
    BN_CTX_free(ctx);
    return 0;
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
        EVP_PKEY_derive(ctx, shared, &slen) > 0 && slen == 32) {
        rc = 0;
    }

    EVP_PKEY_CTX_free(ctx);
    EVP_PKEY_free(peer);
    EVP_PKEY_free(pkey);
    return rc;
}

int noise_hkdf_sha256(const uint8_t *salt, size_t salt_len,
                      const uint8_t *ikm, size_t ikm_len,
                      uint8_t *okm, size_t okm_len) {
    uint8_t prk[32];
    unsigned int prk_len = 0;
    uint8_t zero_salt[32] = {0};
    if (!salt || salt_len == 0) {
        salt = zero_salt;
        salt_len = 32;
    }
    if (!HMAC(EVP_sha256(), salt, (int)salt_len, ikm, ikm_len, prk, &prk_len))
        return -1;

    uint8_t t[32];
    size_t t_len = 0;
    size_t pos = 0;
    uint8_t counter = 1;
    while (pos < okm_len) {
        uint8_t buf[33];
        memcpy(buf, t, t_len);
        buf[t_len] = counter++;
        unsigned int olen = 0;
        if (!HMAC(EVP_sha256(), prk, (int)prk_len, buf, t_len + 1, t, &olen))
            return -1;
        t_len = olen;
        size_t take = (okm_len - pos < t_len) ? (okm_len - pos) : t_len;
        memcpy(okm + pos, t, take);
        pos += take;
    }
    return 0;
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

void noise_init(noise_ctx_t *ctx) {
    memset(ctx, 0, sizeof(*ctx));
    const char *proto = "Noise_XX_25519_AESGCM_SHA256";
    memcpy(ctx->hash, proto, strlen(proto)); /* 28 bytes + 4 zero bytes */
    memcpy(ctx->salt, ctx->hash, 32);
    memcpy(ctx->enc_key, ctx->hash, 32);
    memcpy(ctx->dec_key, ctx->hash, 32);
    noise_authenticate(ctx, WA_MAGIC, sizeof(WA_MAGIC));
}

void noise_authenticate(noise_ctx_t *ctx, const uint8_t *data, size_t len) {
    uint8_t *buf = malloc(32 + len);
    if (!buf) return;
    memcpy(buf, ctx->hash, 32);
    if (len > 0) memcpy(buf + 32, data, len);
    sha256_raw(buf, 32 + len, ctx->hash);
    free(buf);
}

int noise_mix_key(noise_ctx_t *ctx, const uint8_t *ikm, size_t ikm_len) {
    uint8_t okm[64];
    if (noise_hkdf_sha256(ctx->salt, 32, ikm, ikm_len, okm, 64) != 0) return -1;
    memcpy(ctx->salt, okm, 32);
    memcpy(ctx->enc_key, okm + 32, 32);
    memcpy(ctx->dec_key, okm + 32, 32);
    ctx->write_counter = 0;
    ctx->read_counter = 0;
    return 0;
}

int noise_encrypt_and_hash(noise_ctx_t *ctx, const uint8_t *pt, size_t pt_len, uint8_t *out) {
    uint64_t ctr = ctx->write_counter++;
    ctx->read_counter = ctx->write_counter;
    if (noise_aes_gcm_encrypt(ctx->enc_key, ctr, ctx->hash, 32, pt, pt_len, out) != 0)
        return -1;
    noise_authenticate(ctx, out, pt_len + 16);
    return 0;
}

int noise_decrypt_and_hash(noise_ctx_t *ctx, const uint8_t *ct, size_t ct_len, uint8_t *out) {
    if (ct_len < 16) return -1;
    uint64_t ctr = ctx->read_counter++;
    ctx->write_counter = ctx->read_counter;
    if (noise_aes_gcm_decrypt(ctx->dec_key, ctr, ctx->hash, 32, ct, ct_len, out) != 0)
        return -1;
    noise_authenticate(ctx, ct, ct_len);
    return 0;
}

int noise_finish_init(noise_ctx_t *ctx) {
    uint8_t okm[64];
    if (noise_hkdf_sha256(ctx->salt, 32, (const uint8_t *)"", 0, okm, 64) != 0) return -1;
    memcpy(ctx->enc_key, okm, 32);
    memcpy(ctx->dec_key, okm + 32, 32);
    ctx->write_counter = 0;
    ctx->read_counter = 0;
    ctx->split = 1;
    return 0;
}

static int send_wa_frame(ws_tls_t *ws, int with_intro, const uint8_t *data, size_t len) {
    size_t prefix = (with_intro ? 4 : 0) + 3;
    uint8_t *buf = malloc(prefix + len);
    if (!buf) return -1;
    size_t pos = 0;
    if (with_intro) {
        memcpy(buf, WA_MAGIC, 4);
        pos += 4;
    }
    buf[pos++] = (uint8_t)((len >> 16) & 0xFF);
    buf[pos++] = (uint8_t)((len >> 8) & 0xFF);
    buf[pos++] = (uint8_t)(len & 0xFF);
    if (len > 0) memcpy(buf + pos, data, len);
    int rc = ws_tls_send_frame(ws, WS_OP_BINARY, buf, prefix + len);
    free(buf);
    return rc;
}

void noise_free(noise_ctx_t *ctx) {
    free(ctx->in_buf);
    ctx->in_buf = NULL;
    ctx->in_len = 0;
    ctx->in_pos = 0;
}

static int recv_wa_frame(noise_ctx_t *ctx, ws_tls_t *ws, uint8_t **data_out, size_t *len_out) {
    for (;;) {
        size_t avail = ctx->in_len - ctx->in_pos;
        if (avail >= 3) {
            const uint8_t *p = ctx->in_buf + ctx->in_pos;
            size_t flen = ((size_t)p[0] << 16) | ((size_t)p[1] << 8) | p[2];
            if (avail >= 3 + flen) {
                uint8_t *out = malloc(flen ? flen : 1);
                if (!out) return -1;
                if (flen > 0) memcpy(out, p + 3, flen);
                ctx->in_pos += 3 + flen;
                if (ctx->in_pos == ctx->in_len) {
                    if (ctx->in_len > 65536) { free(ctx->in_buf); ctx->in_buf = NULL; }
                    ctx->in_pos = ctx->in_len = 0;
                }
                *data_out = out;
                *len_out = flen;
                return 0;
            }
        }
        uint8_t op = 0;
        uint8_t *raw = NULL;
        size_t raw_len = 0;
        if (ws_tls_recv_frame(ws, &op, &raw, &raw_len) != 0) return -1;
        if (ctx->in_pos > 0) {
            if (avail > 0) memmove(ctx->in_buf, ctx->in_buf + ctx->in_pos, avail);
            ctx->in_len = avail;
            ctx->in_pos = 0;
        }
        uint8_t *nb = realloc(ctx->in_buf, ctx->in_len + raw_len);
        if (!nb) { free(raw); return -1; }
        ctx->in_buf = nb;
        if (raw_len > 0) memcpy(ctx->in_buf + ctx->in_len, raw, raw_len);
        ctx->in_len += raw_len;
        free(raw);
    }
}

int noise_handshake(noise_ctx_t *ctx, ws_tls_t *ws,
                    const noise_keypair_t *static_kp,
                    const uint8_t *client_payload, size_t payload_len) {
    noise_init(ctx);

    noise_keypair_t eph;
    if (noise_x25519_keygen(&eph) != 0) return -1;
    noise_authenticate(ctx, eph.pub, 32);

    pb_buf_t hello;
    pb_buf_init(&hello);
    if (pb_encode_client_hello(eph.pub, &hello) != 0) { pb_buf_free(&hello); return -1; }
    int rc = send_wa_frame(ws, 1, hello.data, hello.len);
    pb_buf_free(&hello);
    if (rc != 0) return -1;

    uint8_t *srv_raw = NULL;
    size_t srv_len = 0;
    if (recv_wa_frame(ctx, ws, &srv_raw, &srv_len) != 0) return -1;

    wa_server_hello_t sh;
    if (pb_decode_server_hello(srv_raw, srv_len, &sh) != 0) {
        free(srv_raw);
        return -1;
    }
    free(srv_raw);

    noise_authenticate(ctx, sh.ephemeral, 32);
    uint8_t shared[32];
    if (noise_x25519_dh(eph.priv, sh.ephemeral, shared) != 0 ||
        noise_mix_key(ctx, shared, 32) != 0) {
        wa_server_hello_free(&sh);
        return -1;
    }

    uint8_t *srv_stat = malloc(sh.static_len);
    uint8_t *srv_cert = malloc(sh.payload_len);
    if (!srv_stat || !srv_cert) {
        free(srv_stat); free(srv_cert);
        wa_server_hello_free(&sh);
        return -1;
    }

    if (noise_decrypt_and_hash(ctx, sh.static_enc, sh.static_len, srv_stat) != 0 ||
        noise_x25519_dh(eph.priv, srv_stat, shared) != 0 ||
        noise_mix_key(ctx, shared, 32) != 0 ||
        noise_decrypt_and_hash(ctx, sh.payload_enc, sh.payload_len, srv_cert) != 0) {
        free(srv_stat); free(srv_cert);
        wa_server_hello_free(&sh);
        return -1;
    }
    free(srv_stat);
    free(srv_cert);

    uint8_t stat_enc[48];
    if (noise_encrypt_and_hash(ctx, static_kp->pub, 32, stat_enc) != 0 ||
        noise_x25519_dh(static_kp->priv, sh.ephemeral, shared) != 0 ||
        noise_mix_key(ctx, shared, 32) != 0) {
        wa_server_hello_free(&sh);
        return -1;
    }
    wa_server_hello_free(&sh);

    uint8_t *pay_enc = malloc(payload_len + 16);
    if (!pay_enc) return -1;
    if (noise_encrypt_and_hash(ctx, client_payload, payload_len, pay_enc) != 0) {
        free(pay_enc);
        return -1;
    }

    pb_buf_t fin;
    pb_buf_init(&fin);
    rc = pb_encode_client_finish(stat_enc, sizeof(stat_enc), pay_enc, payload_len + 16, &fin);
    free(pay_enc);
    if (rc != 0) { pb_buf_free(&fin); return -1; }

    rc = send_wa_frame(ws, 0, fin.data, fin.len);
    pb_buf_free(&fin);
    if (rc != 0) return -1;

    return noise_finish_init(ctx);
}

int noise_send(noise_ctx_t *ctx, ws_tls_t *ws, const uint8_t *pt, size_t pt_len) {
    uint8_t *ct = malloc(pt_len + 16);
    if (!ct) return -1;
    if (noise_aes_gcm_encrypt(ctx->enc_key, ctx->write_counter++, NULL, 0, pt, pt_len, ct) != 0) {
        free(ct);
        return -1;
    }
    int rc = send_wa_frame(ws, 0, ct, pt_len + 16);
    free(ct);
    return rc;
}

int noise_recv(noise_ctx_t *ctx, ws_tls_t *ws, uint8_t **pt_out, size_t *pt_len) {
    uint8_t *ct = NULL;
    size_t ct_len = 0;
    if (recv_wa_frame(ctx, ws, &ct, &ct_len) != 0) {
        fprintf(stderr, "[noise] recv_wa_frame failed\n");
        return -1;
    }
    if (ct_len < 16) {
        fprintf(stderr, "[noise] frame too short (%zu bytes)\n", ct_len);
        free(ct);
        return -1;
    }
    size_t plen = ct_len - 16;
    uint8_t *pt = malloc(plen ? plen : 1);
    if (!pt) { free(ct); return -1; }
    if (noise_aes_gcm_decrypt(ctx->dec_key, ctx->read_counter++, NULL, 0, ct, ct_len, pt) != 0) {
        fprintf(stderr, "[noise] aes-gcm decrypt failed (counter=%llu, ct_len=%zu)\n",
                (unsigned long long)(ctx->read_counter - 1), ct_len);
        free(ct);
        free(pt);
        return -1;
    }
    free(ct);
    *pt_out = pt;
    *pt_len = plen;
    return 0;
}
