#ifndef SENDER_KEY_H
#define SENDER_KEY_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t key_id;
    uint32_t iteration;
    uint8_t chain_key[32];
    uint8_t sig_pub[32];
    uint8_t sig_priv[32];
    int has_priv;
} wa_sender_key_t;

int signal_sk_keygen(wa_sender_key_t *sk);
int signal_sk_encode_dist(const wa_sender_key_t *sk, const char *group_id,
                          uint8_t **out, size_t *out_len);
int signal_sk_parse_dist(const uint8_t *pb, size_t len, char *group_id,
                         size_t gcap, wa_sender_key_t *sk);
int signal_sk_encrypt(wa_sender_key_t *sk, const uint8_t *pt, size_t pt_len,
                      uint8_t **ct_out, size_t *ct_len);
int signal_sk_decrypt(wa_sender_key_t *sk, const uint8_t *ct, size_t ct_len,
                      uint8_t **pt_out, size_t *pt_len);

#endif
