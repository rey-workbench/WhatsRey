#ifndef NOISE_INTERNAL_H
#define NOISE_INTERNAL_H

#include "noise.h"
#include <openssl/bn.h>

extern const uint8_t NOISE_WA_MAGIC[4];

typedef struct { BIGNUM *x, *y, *z, *t; } ed_pt_t;

void noise_sha256_raw(const uint8_t *data, size_t len, uint8_t out[32]);
void noise_sha512_raw(const uint8_t *data, size_t len, uint8_t out[64]);

void ed_pt_init(ed_pt_t *p);
void ed_pt_free(ed_pt_t *p);
void ed_bn_from_le(BIGNUM *out, const uint8_t *le, size_t len);
void ed_bn_to_le(const BIGNUM *in, uint8_t *le, size_t len);
void ed_scalarmult(ed_pt_t *out, const BIGNUM *s, const BIGNUM *p, const BIGNUM *d2, BN_CTX *ctx);
void ed_encode_point(const ed_pt_t *pt, const BIGNUM *p, BN_CTX *ctx, uint8_t out[32]);
void ed_init_params(BIGNUM **p, BIGNUM **q, BIGNUM **d2, BN_CTX *ctx);

int noise_send_wa_frame(ws_tls_t *ws, int with_intro, const uint8_t *data, size_t len);
int noise_recv_wa_frame(noise_ctx_t *ctx, ws_tls_t *ws, uint8_t **data_out, size_t *len_out);

#endif
