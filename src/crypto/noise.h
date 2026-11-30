#ifndef NOISE_H
#define NOISE_H

#include "net/ws_tls.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t priv[32];
    uint8_t pub[32];
} noise_keypair_t;

typedef struct {
    uint8_t hash[32];
    uint8_t salt[32];
    uint8_t enc_key[32];
    uint8_t dec_key[32];
    uint64_t write_counter;
    uint64_t read_counter;
    int split;
    uint8_t *in_buf;
    size_t in_len;
    size_t in_pos;
} noise_ctx_t;

int noise_x25519_keygen(noise_keypair_t *kp);
int noise_x25519_dh(const uint8_t priv[32], const uint8_t pub[32], uint8_t shared[32]);
int noise_xeddsa_sign(const uint8_t priv[32], const uint8_t *msg, size_t msg_len, uint8_t sig[64]);
int noise_xeddsa_ed_pubkey(const uint8_t priv[32], uint8_t ed_pub[32]);
int noise_hkdf_sha256(const uint8_t *salt, size_t salt_len,
                      const uint8_t *ikm, size_t ikm_len,
                      uint8_t *okm, size_t okm_len);
int noise_aes_gcm_encrypt(const uint8_t key[32], uint64_t counter,
                          const uint8_t *aad, size_t aad_len,
                          const uint8_t *pt, size_t pt_len,
                          uint8_t *ct_out);
int noise_aes_gcm_decrypt(const uint8_t key[32], uint64_t counter,
                          const uint8_t *aad, size_t aad_len,
                          const uint8_t *ct, size_t ct_len,
                          uint8_t *pt_out);

void noise_init(noise_ctx_t *ctx);
void noise_free(noise_ctx_t *ctx);
void noise_authenticate(noise_ctx_t *ctx, const uint8_t *data, size_t len);
int noise_mix_key(noise_ctx_t *ctx, const uint8_t *ikm, size_t ikm_len);
int noise_encrypt_and_hash(noise_ctx_t *ctx, const uint8_t *pt, size_t pt_len, uint8_t *out);
int noise_decrypt_and_hash(noise_ctx_t *ctx, const uint8_t *ct, size_t ct_len, uint8_t *out);
int noise_finish_init(noise_ctx_t *ctx);

int noise_handshake(noise_ctx_t *ctx, ws_tls_t *ws,
                    const noise_keypair_t *static_kp,
                    const uint8_t *client_payload, size_t payload_len);
int noise_send(noise_ctx_t *ctx, ws_tls_t *ws, const uint8_t *pt, size_t pt_len);
int noise_recv(noise_ctx_t *ctx, ws_tls_t *ws, uint8_t **pt_out, size_t *pt_len);

#endif
