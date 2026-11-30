#ifndef SIG_INTERNAL_H
#define SIG_INTERNAL_H

#include "signal.h"

void sig_strip_05(const uint8_t *in, size_t len, uint8_t out[32]);
int sig_chain_step(uint8_t chain_key[32], uint8_t cipher_key[32],
                   uint8_t mac_key[32], uint8_t iv[16]);
int sig_aes_cbc_encrypt(const uint8_t key[32], const uint8_t iv[16],
                        const uint8_t *pt, size_t pt_len,
                        uint8_t **ct_out, size_t *ct_len);
void sig_compute_mac(const uint8_t mac_key[32], const uint8_t sender_id[32],
                     const uint8_t recv_id[32], const uint8_t *ver_and_proto,
                     size_t len, uint8_t mac8[8]);
int sig_hmac_sha256_v(const uint8_t *key, size_t klen, const uint8_t *const *parts,
                      const size_t *lens, size_t nparts, uint8_t out[32]);

#endif
