#include "noise_internal.h"

void ed_pt_init(ed_pt_t *p) {
    p->x = BN_new(); p->y = BN_new(); p->z = BN_new(); p->t = BN_new();
}

void ed_pt_free(ed_pt_t *p) {
    BN_free(p->x); BN_free(p->y); BN_free(p->z); BN_free(p->t);
}

void ed_bn_from_le(BIGNUM *out, const uint8_t *le, size_t len) {
    uint8_t be[64];
    for (size_t i = 0; i < len; ++i) be[i] = le[len - 1 - i];
    BN_bin2bn(be, (int)len, out);
}

void ed_bn_to_le(const BIGNUM *in, uint8_t *le, size_t len) {
    uint8_t be[64] = {0};
    int n = BN_num_bytes(in);
    if (n > 0 && (size_t)n <= len) BN_bn2bin(in, be + (len - (size_t)n));
    for (size_t i = 0; i < len; ++i) le[i] = be[len - 1 - i];
}

static void ed_add(ed_pt_t *r, const ed_pt_t *a, const ed_pt_t *b,
                   const BIGNUM *p, const BIGNUM *d2, BN_CTX *ctx) {
    BIGNUM *A = BN_new(), *B = BN_new(), *C = BN_new(), *D = BN_new();
    BIGNUM *E = BN_new(), *F = BN_new(), *G = BN_new(), *H = BN_new(), *tmp = BN_new();
    BN_mod_sub(A, a->y, a->x, p, ctx); BN_mod_sub(tmp, b->y, b->x, p, ctx); BN_mod_mul(A, A, tmp, p, ctx);
    BN_mod_add(B, a->y, a->x, p, ctx); BN_mod_add(tmp, b->y, b->x, p, ctx); BN_mod_mul(B, B, tmp, p, ctx);
    BN_mod_mul(C, a->t, b->t, p, ctx); BN_mod_mul(C, C, d2, p, ctx);
    BN_mod_mul(D, a->z, b->z, p, ctx); BN_mod_add(D, D, D, p, ctx);
    BN_mod_sub(E, B, A, p, ctx); BN_mod_sub(F, D, C, p, ctx);
    BN_mod_add(G, D, C, p, ctx); BN_mod_add(H, B, A, p, ctx);
    BN_mod_mul(r->x, E, F, p, ctx); BN_mod_mul(r->y, G, H, p, ctx);
    BN_mod_mul(r->t, E, H, p, ctx); BN_mod_mul(r->z, F, G, p, ctx);
    BN_free(A); BN_free(B); BN_free(C); BN_free(D);
    BN_free(E); BN_free(F); BN_free(G); BN_free(H); BN_free(tmp);
}

void ed_scalarmult(ed_pt_t *out, const BIGNUM *s, const BIGNUM *p,
                   const BIGNUM *d2, BN_CTX *ctx) {
    ed_pt_t base, acc, tmp;
    ed_pt_init(&base); ed_pt_init(&acc); ed_pt_init(&tmp);
    BN_hex2bn(&base.x, "216936D3CD6E53FEC0A4E231FDD6DC5C692CC7609525A7B2C9562D608F25D51A");
    BN_hex2bn(&base.y, "6666666666666666666666666666666666666666666666666666666666666658");
    BN_one(base.z); BN_mod_mul(base.t, base.x, base.y, p, ctx);
    BN_zero(acc.x); BN_one(acc.y); BN_one(acc.z); BN_zero(acc.t);

    for (int i = BN_num_bits(s) - 1; i >= 0; --i) {
        ed_add(&tmp, &acc, &acc, p, d2, ctx);
        BN_copy(acc.x, tmp.x); BN_copy(acc.y, tmp.y); BN_copy(acc.z, tmp.z); BN_copy(acc.t, tmp.t);
        if (BN_is_bit_set(s, i)) {
            ed_add(&tmp, &acc, &base, p, d2, ctx);
            BN_copy(acc.x, tmp.x); BN_copy(acc.y, tmp.y); BN_copy(acc.z, tmp.z); BN_copy(acc.t, tmp.t);
        }
    }
    BN_copy(out->x, acc.x); BN_copy(out->y, acc.y); BN_copy(out->z, acc.z); BN_copy(out->t, acc.t);
    ed_pt_free(&base); ed_pt_free(&acc); ed_pt_free(&tmp);
}

void ed_encode_point(const ed_pt_t *pt, const BIGNUM *p, BN_CTX *ctx, uint8_t out[32]) {
    BIGNUM *zinv = BN_new(), *x = BN_new(), *y = BN_new();
    BN_mod_inverse(zinv, pt->z, p, ctx);
    BN_mod_mul(x, pt->x, zinv, p, ctx);
    BN_mod_mul(y, pt->y, zinv, p, ctx);
    ed_bn_to_le(y, out, 32);
    if (BN_is_odd(x)) out[31] |= 0x80;
    BN_free(zinv); BN_free(x); BN_free(y);
}

void ed_init_params(BIGNUM **p, BIGNUM **q, BIGNUM **d2, BN_CTX *ctx) {
    *p = NULL; *q = NULL; *d2 = NULL;
    BN_hex2bn(p, "7FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFED");
    BN_hex2bn(q, "1000000000000000000000000000000014DEF9DEA2F79CD65812631A5CF5D3ED");
    BIGNUM *n1 = BN_new(), *n2 = BN_new(), *inv = BN_new(), *d = BN_new();
    BN_set_word(n1, 121665); BN_set_word(n2, 121666);
    BN_mod_inverse(inv, n2, *p, ctx);
    BN_mod_mul(d, n1, inv, *p, ctx);
    BN_mod_sub(d, *p, d, *p, ctx);
    *d2 = BN_new();
    BN_mod_add(*d2, d, d, *p, ctx);
    BN_free(n1); BN_free(n2); BN_free(inv); BN_free(d);
}
