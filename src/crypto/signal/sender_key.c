#include "crypto/signal/sender_key.h"
#include "crypto/signal/internal.h"
#include "crypto/noise/noise.h"
#include "proto/protobuf/pb.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/kdf.h>
#include <openssl/rand.h>
#include <stdlib.h>
#include <string.h>

static void sk_step(uint8_t ck[32], uint8_t iv[16], uint8_t key[32]) {
    uint8_t b1 = 1, b2 = 2, seed[32], okm[48]; unsigned int sl = 32;
    HMAC(EVP_sha256(), ck, 32, &b1, 1, seed, &sl); HMAC(EVP_sha256(), ck, 32, &b2, 1, ck, &sl);
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_HKDF, NULL); size_t ol = sizeof(okm);
    if (pctx && EVP_PKEY_derive_init(pctx) > 0 && EVP_PKEY_CTX_set_hkdf_md(pctx, EVP_sha256()) > 0 &&
        EVP_PKEY_CTX_set1_hkdf_key(pctx, seed, 32) > 0 &&
        EVP_PKEY_CTX_add1_hkdf_info(pctx, (const unsigned char *)"WhisperGroup", 12) > 0 &&
        EVP_PKEY_derive(pctx, okm, &ol) > 0) { memcpy(iv, okm, 16); memcpy(key, okm + 16, 32); }
    EVP_PKEY_CTX_free(pctx);
}

int signal_sk_keygen(wa_sender_key_t *sk) {
    memset(sk, 0, sizeof(*sk)); noise_keypair_t kp;
    if (RAND_bytes((uint8_t *)&sk->key_id, 4) != 1 || RAND_bytes(sk->chain_key, 32) != 1 || noise_x25519_keygen(&kp) != 0) return -1;
    sk->key_id &= 0x7FFFFFFF; memcpy(sk->sig_pub, kp.pub, 32); memcpy(sk->sig_priv, kp.priv, 32); sk->has_priv = 1; return 0;
}

int signal_sk_encode_dist(const wa_sender_key_t *sk, const char *group_id, uint8_t **out, size_t *out_len) {
    pb_buf_t ax, wr, msg; pb_buf_init(&ax); pb_buf_init(&wr); pb_buf_init(&msg);
    uint8_t v = 0x33, pub33[33] = {0x05}; memcpy(pub33 + 1, sk->sig_pub, 32);
    pb_buf_append(&ax, &v, 1); pb_write_u32(&ax, 1, sk->key_id); pb_write_u32(&ax, 2, sk->iteration);
    pb_write_bytes(&ax, 3, sk->chain_key, 32); pb_write_bytes(&ax, 4, pub33, 33);
    pb_write_string(&wr, 1, group_id); pb_write_bytes(&wr, 2, ax.data, ax.len);
    uint8_t pad = 0x01; pb_write_bytes(&msg, 2, wr.data, wr.len); pb_buf_append(&msg, &pad, 1);
    pb_buf_free(&ax); pb_buf_free(&wr); *out = msg.data; *out_len = msg.len; return 0;
}

static int parse_sk_fields(const uint8_t *p, size_t n, wa_sender_key_t *sk, const uint8_t **ct, size_t *cl) {
    if (n < 2 || p[0] != 0x33) return -1;
    size_t pos = 1, sl = 0; uint32_t fn; uint8_t wt; uint64_t v; const uint8_t *sub;
    while (pos < n && pb_read_tag(p, n, &pos, &fn, &wt) == 0) {
        if (wt == 0 && (fn == 1 || fn == 2) && pb_read_varint(p, n, &pos, &v) == 0) {
            if (fn == 1) sk->key_id = (uint32_t)v; else sk->iteration = (uint32_t)v;
        } else if (wt == 2 && pb_read_sub(p, n, &pos, &sub, &sl) == 0) {
            if (fn == 3 && !ct && sl == 32) memcpy(sk->chain_key, sub, 32);
            else if (fn == 4 && !ct) sig_strip_05(sub, sl, sk->sig_pub);
            else if (fn == 3 && ct) { *ct = sub; *cl = sl; }
        } else if (pb_skip_field(p, n, &pos, wt) != 0) return -1;
    }
    return 0;
}

int signal_sk_parse_dist(const uint8_t *pb, size_t len, char *group_id, size_t gcap, wa_sender_key_t *sk) {
    size_t pos = 0, sn = 0, an = 0; uint32_t fn; uint8_t wt; const uint8_t *s, *ax;
    while (pos < len && pb_read_tag(pb, len, &pos, &fn, &wt) == 0) {
        if (fn == 2 && wt == 2 && pb_read_sub(pb, len, &pos, &s, &sn) == 0) {
            size_t sp = 0; int got = 0; memset(sk, 0, sizeof(*sk));
            while (sp < sn && pb_read_tag(s, sn, &sp, &fn, &wt) == 0) {
                if (fn == 1 && wt == 2) pb_read_str(s, sn, &sp, group_id, gcap);
                else if (fn == 2 && wt == 2 && pb_read_sub(s, sn, &sp, &ax, &an) == 0) {
                    if (parse_sk_fields(ax, an, sk, NULL, NULL) == 0) got = 1;
                } else if (pb_skip_field(s, sn, &sp, wt) != 0) break;
            }
            return got ? 0 : -1;
        } else if (pb_skip_field(pb, len, &pos, wt) != 0) break;
    }
    return -1;
}

int signal_sk_encrypt(wa_sender_key_t *sk, const uint8_t *pt, size_t pt_len, uint8_t **ct_out, size_t *ct_len) {
    if (!sk->has_priv) return -1;
    uint8_t iv[16], key[32], *aes = NULL, v = 0x33, sig[64]; size_t alen = 0;
    sk_step(sk->chain_key, iv, key);
    if (sig_aes_cbc_encrypt(key, iv, pt, pt_len, &aes, &alen) != 0) return -1;
    pb_buf_t b; pb_buf_init(&b); pb_buf_append(&b, &v, 1);
    pb_write_u32(&b, 1, sk->key_id); pb_write_u32(&b, 2, sk->iteration++); pb_write_bytes(&b, 3, aes, alen); free(aes);
    if (noise_xeddsa_sign(sk->sig_priv, b.data, b.len, sig) != 0) { pb_buf_free(&b); return -1; }
    pb_buf_append(&b, sig, 64); *ct_out = b.data; *ct_len = b.len; return 0;
}

int signal_sk_decrypt(wa_sender_key_t *sk, const uint8_t *ct, size_t ct_len, uint8_t **pt_out, size_t *pt_len) {
    if (ct_len < 66) return -1;
    wa_sender_key_t msg_sk = *sk; const uint8_t *enc = NULL; size_t elen = 0;
    if (parse_sk_fields(ct, ct_len - 64, &msg_sk, &enc, &elen) != 0 || !enc) return -1;
    if (msg_sk.iteration < sk->iteration || msg_sk.iteration - sk->iteration > 2000) return -1;
    uint8_t iv[16], key[32];
    while (sk->iteration <= msg_sk.iteration) { sk_step(sk->chain_key, iv, key); sk->iteration++; }
    return signal_aes_cbc_decrypt(key, iv, enc, elen, pt_out, pt_len);
}
