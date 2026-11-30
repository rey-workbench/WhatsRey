#ifndef PB_H
#define PB_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} pb_buf_t;

void pb_buf_init(pb_buf_t *b);
void pb_buf_free(pb_buf_t *b);
int pb_buf_append(pb_buf_t *b, const uint8_t *src, size_t len);
int pb_write_varint(pb_buf_t *b, uint64_t v);
int pb_write_tag(pb_buf_t *b, uint32_t field, uint8_t wire_type);
int pb_write_u32(pb_buf_t *b, uint32_t field, uint32_t v);
int pb_write_u64(pb_buf_t *b, uint32_t field, uint64_t v);
int pb_write_bool(pb_buf_t *b, uint32_t field, int v);
int pb_write_bytes(pb_buf_t *b, uint32_t field, const uint8_t *data, size_t len);
int pb_write_string(pb_buf_t *b, uint32_t field, const char *s);

int pb_read_varint(const uint8_t *buf, size_t len, size_t *pos, uint64_t *out);
int pb_read_tag(const uint8_t *buf, size_t len, size_t *pos, uint32_t *fn, uint8_t *wt);
int pb_read_sub(const uint8_t *buf, size_t len, size_t *pos, const uint8_t **sub, size_t *slen);
int pb_read_str(const uint8_t *buf, size_t len, size_t *pos, char *out, size_t cap);

int pb_encode_client_hello(const uint8_t eph[32], pb_buf_t *out);
int pb_encode_client_finish(const uint8_t *stat, size_t stat_len,
                            const uint8_t *payload, size_t payload_len,
                            pb_buf_t *out);

typedef struct {
    uint8_t ephemeral[32];
    size_t ephemeral_len;
    uint8_t *static_enc;
    size_t static_len;
    uint8_t *payload_enc;
    size_t payload_len;
} wa_server_hello_t;

int pb_decode_server_hello(const uint8_t *buf, size_t len, wa_server_hello_t *out);
void wa_server_hello_free(wa_server_hello_t *sh);

typedef struct {
    uint32_t reg_id;
    uint8_t identity_pub[32];
    uint32_t skey_id;
    uint8_t skey_pub[32];
    uint8_t skey_sig[64];
} wa_reg_data_t;

int pb_encode_client_payload_reg(const wa_reg_data_t *reg, pb_buf_t *out);
int pb_encode_client_payload_login(uint64_t username, uint32_t device, pb_buf_t *out);

typedef struct {
    const uint8_t *details;
    size_t details_len;
    const uint8_t *hmac;
    size_t hmac_len;
    uint32_t account_type;
} wa_adv_hmac_t;

typedef struct {
    const uint8_t *details;
    size_t details_len;
    const uint8_t *account_sig_key;
    size_t account_sig_key_len;
    const uint8_t *account_sig;
    size_t account_sig_len;
} wa_adv_signed_t;

int pb_decode_adv_hmac(const uint8_t *buf, size_t len, wa_adv_hmac_t *out);
int pb_decode_adv_signed(const uint8_t *buf, size_t len, wa_adv_signed_t *out);
int pb_decode_adv_key_index(const uint8_t *buf, size_t len, uint32_t *key_index_out);
int pb_encode_adv_signed_reply(const wa_adv_signed_t *in, const uint8_t device_sig[64], pb_buf_t *out);

void pb_write_be32(uint8_t out[4], uint32_t v);
void pb_write_be24(uint8_t out[3], uint32_t v);
int pb_skip_field(const uint8_t *buf, size_t len, size_t *pos, uint8_t wire);

#endif
