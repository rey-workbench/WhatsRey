#include "signal_wa.h"
#include "proto/pb.h"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void strip_05(const uint8_t *in, size_t len, uint8_t out[32]) {
    if (len == 33 && in[0] == 0x05) memcpy(out, in + 1, 32);
    else if (len >= 32) memcpy(out, in, 32);
    else memset(out, 0, 32);
}

int signal_hkdf_info(const uint8_t *salt, size_t salt_len,
                     const uint8_t *ikm, size_t ikm_len,
                     const char *info, uint8_t *okm, size_t okm_len) {
    uint8_t zero_salt[32] = {0};
    if (!salt || salt_len == 0) {
        salt = zero_salt;
        salt_len = 32;
    }
    uint8_t prk[32];
    unsigned int prk_len = 0;
    if (!HMAC(EVP_sha256(), salt, (int)salt_len, ikm, ikm_len, prk, &prk_len))
        return -1;

    size_t info_len = info ? strlen(info) : 0;
    uint8_t t[32];
    size_t t_len = 0, pos = 0;
    uint8_t ctr = 1;
    while (pos < okm_len) {
        uint8_t *buf = malloc(t_len + info_len + 1);
        if (!buf) return -1;
        if (t_len > 0) memcpy(buf, t, t_len);
        if (info_len > 0) memcpy(buf + t_len, info, info_len);
        buf[t_len + info_len] = ctr++;
        unsigned int olen = 0;
        int ok = HMAC(EVP_sha256(), prk, (int)prk_len, buf, t_len + info_len + 1, t, &olen) != NULL;
        free(buf);
        if (!ok) return -1;
        t_len = olen;
        size_t take = (okm_len - pos < t_len) ? (okm_len - pos) : t_len;
        memcpy(okm + pos, t, take);
        pos += take;
    }
    return 0;
}

static int chain_step(uint8_t chain_key[32], uint8_t cipher_key[32],
                      uint8_t mac_key[32], uint8_t iv[16]) {
    uint8_t msg_seed[32], next_ck[32];
    unsigned int olen = 0;
    uint8_t c1 = 0x01, c2 = 0x02;
    if (!HMAC(EVP_sha256(), chain_key, 32, &c1, 1, msg_seed, &olen)) return -1;
    if (!HMAC(EVP_sha256(), chain_key, 32, &c2, 1, next_ck, &olen)) return -1;
    memcpy(chain_key, next_ck, 32);

    uint8_t okm[80];
    if (signal_hkdf_info(NULL, 0, msg_seed, 32, "WhisperMessageKeys", okm, sizeof(okm)) != 0)
        return -1;
    memcpy(cipher_key, okm, 32);
    memcpy(mac_key, okm + 32, 32);
    memcpy(iv, okm + 64, 16);
    return 0;
}

static int aes_cbc_encrypt(const uint8_t key[32], const uint8_t iv[16],
                           const uint8_t *pt, size_t pt_len,
                           uint8_t **ct_out, size_t *ct_len) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return -1;
    uint8_t *ct = malloc(pt_len + 32);
    if (!ct) { EVP_CIPHER_CTX_free(ctx); return -1; }
    int outl = 0, finl = 0, rc = -1;
    if (EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), NULL, key, iv) == 1 &&
        EVP_EncryptUpdate(ctx, ct, &outl, pt, (int)pt_len) == 1 &&
        EVP_EncryptFinal_ex(ctx, ct + outl, &finl) == 1) {
        *ct_out = ct;
        *ct_len = (size_t)(outl + finl);
        rc = 0;
    } else {
        free(ct);
    }
    EVP_CIPHER_CTX_free(ctx);
    return rc;
}

static int aes_cbc_decrypt(const uint8_t key[32], const uint8_t iv[16],
                           const uint8_t *ct, size_t ct_len,
                           uint8_t **pt_out, size_t *pt_len) {
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return -1;
    uint8_t *pt = malloc(ct_len + 16);
    if (!pt) { EVP_CIPHER_CTX_free(ctx); return -1; }
    int outl = 0, finl = 0, rc = -1;
    if (EVP_DecryptInit_ex(ctx, EVP_aes_256_cbc(), NULL, key, iv) == 1 &&
        EVP_DecryptUpdate(ctx, pt, &outl, ct, (int)ct_len) == 1 &&
        EVP_DecryptFinal_ex(ctx, pt + outl, &finl) == 1) {
        *pt_out = pt;
        *pt_len = (size_t)(outl + finl);
        rc = 0;
    } else {
        free(pt);
    }
    EVP_CIPHER_CTX_free(ctx);
    return rc;
}

static void compute_signal_mac(const uint8_t mac_key[32],
                               const uint8_t sender_id[32],
                               const uint8_t recv_id[32],
                               const uint8_t *ver_and_proto, size_t len,
                               uint8_t mac8[8]) {
    size_t tot = 33 + 33 + len;
    uint8_t *buf = malloc(tot);
    if (!buf) { memset(mac8, 0, 8); return; }
    buf[0] = 0x05; memcpy(buf + 1, sender_id, 32);
    buf[33] = 0x05; memcpy(buf + 34, recv_id, 32);
    memcpy(buf + 66, ver_and_proto, len);

    uint8_t full[32];
    unsigned int flen = 0;
    HMAC(EVP_sha256(), mac_key, 32, buf, tot, full, &flen);
    memcpy(mac8, full, 8);
    free(buf);
}

int signal_init_outbound(wa_signal_session_t *sess,
                         const noise_keypair_t *our_ident,
                         uint32_t remote_reg_id,
                         const uint8_t remote_ident[32],
                         uint32_t remote_skey_id,
                         const uint8_t remote_skey_pub[32],
                         int has_prekey,
                         uint32_t remote_prekey_id,
                         const uint8_t remote_prekey_pub[32]) {
    memset(sess, 0, sizeof(*sess));
    noise_keypair_t base_kp;
    if (noise_x25519_keygen(&base_kp) != 0) return -1;
    if (noise_x25519_keygen(&sess->send_ratchet) != 0) return -1;

    uint8_t master[32 + 32 * 4];
    memset(master, 0xFF, 32);
    size_t mlen = 32;
    if (noise_x25519_dh(our_ident->priv, remote_skey_pub, master + mlen) != 0) return -1;
    mlen += 32;
    if (noise_x25519_dh(base_kp.priv, remote_ident, master + mlen) != 0) return -1;
    mlen += 32;
    if (noise_x25519_dh(base_kp.priv, remote_skey_pub, master + mlen) != 0) return -1;
    mlen += 32;
    if (has_prekey) {
        if (noise_x25519_dh(base_kp.priv, remote_prekey_pub, master + mlen) != 0) return -1;
        mlen += 32;
    }

    uint8_t okm[64];
    if (signal_hkdf_info(NULL, 0, master, mlen, "WhisperText", okm, 64) != 0) return -1;

    uint8_t dh_rat[32], rat_okm[64];
    if (noise_x25519_dh(sess->send_ratchet.priv, remote_skey_pub, dh_rat) != 0) return -1;
    if (signal_hkdf_info(okm, 32, dh_rat, 32, "WhisperRatchet", rat_okm, 64) != 0) return -1;

    memcpy(sess->root_key, rat_okm, 32);
    memcpy(sess->send_chain, rat_okm + 32, 32);
    memcpy(sess->recv_ratchet_pub, remote_skey_pub, 32);
    sess->has_recv_ratchet = 1;
    memcpy(sess->remote_ident, remote_ident, 32);
    sess->pending_pkmsg = 1;
    sess->remote_reg_id = remote_reg_id;
    sess->remote_skey_id = remote_skey_id;
    sess->has_remote_prekey = has_prekey;
    sess->remote_prekey_id = remote_prekey_id;
    memcpy(sess->base_pub, base_kp.pub, 32);
    return 0;
}

int signal_encrypt(wa_signal_session_t *sess,
                   const noise_keypair_t *our_ident,
                   uint32_t our_reg_id,
                   const uint8_t *pt, size_t pt_len,
                   uint8_t **out, size_t *out_len,
                   int *is_pkmsg_out) {
    uint8_t ck[32], mk[32], iv[16];
    if (chain_step(sess->send_chain, ck, mk, iv) != 0) return -1;

    uint8_t *ct = NULL;
    size_t ct_len = 0;
    if (aes_cbc_encrypt(ck, iv, pt, pt_len, &ct, &ct_len) != 0) return -1;

    uint8_t rat33[33];
    rat33[0] = 0x05;
    memcpy(rat33 + 1, sess->send_ratchet.pub, 32);

    pb_buf_t msg_pb;
    pb_buf_init(&msg_pb);
    pb_write_bytes(&msg_pb, 1, rat33, 33);
    pb_write_u32(&msg_pb, 2, sess->send_n++);
    pb_write_u32(&msg_pb, 3, sess->prev_n);
    pb_write_bytes(&msg_pb, 4, ct, ct_len);
    free(ct);

    pb_buf_t wire_msg;
    pb_buf_init(&wire_msg);
    uint8_t ver = 0x33;
    pb_buf_append(&wire_msg, &ver, 1);
    pb_buf_append(&wire_msg, msg_pb.data, msg_pb.len);
    pb_buf_free(&msg_pb);

    uint8_t mac8[8];
    compute_signal_mac(mk, our_ident->pub, sess->remote_ident,
                       wire_msg.data, wire_msg.len, mac8);
    pb_buf_append(&wire_msg, mac8, 8);

    if (!sess->pending_pkmsg) {
        *out = wire_msg.data;
        *out_len = wire_msg.len;
        *is_pkmsg_out = 0;
        return 0;
    }

    uint8_t base33[33], id33[33];
    base33[0] = 0x05; memcpy(base33 + 1, sess->base_pub, 32);
    id33[0] = 0x05; memcpy(id33 + 1, our_ident->pub, 32);

    pb_buf_t pk_pb;
    pb_buf_init(&pk_pb);
    if (sess->has_remote_prekey) pb_write_u32(&pk_pb, 1, sess->remote_prekey_id);
    pb_write_bytes(&pk_pb, 2, base33, 33);
    pb_write_bytes(&pk_pb, 3, id33, 33);
    pb_write_bytes(&pk_pb, 4, wire_msg.data, wire_msg.len);
    pb_write_u32(&pk_pb, 5, our_reg_id);
    pb_write_u32(&pk_pb, 6, sess->remote_skey_id);
    pb_buf_free(&wire_msg);

    pb_buf_t pk_wire;
    pb_buf_init(&pk_wire);
    pb_buf_append(&pk_wire, &ver, 1);
    pb_buf_append(&pk_wire, pk_pb.data, pk_pb.len);
    pb_buf_free(&pk_pb);

    *out = pk_wire.data;
    *out_len = pk_wire.len;
    *is_pkmsg_out = 1;
    return 0;
}

static int parse_signal_msg_pb(const uint8_t *buf, size_t len,
                               uint8_t rat_pub[32], uint32_t *ctr_out,
                               const uint8_t **ct_out, size_t *ct_len_out) {
    size_t pos = 0;
    int got_rat = 0, got_ct = 0;
    *ctr_out = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 0) {
            uint64_t v = 0;
            if (pb_read_varint(buf, len, &pos, &v) != 0) return -1;
            if (field == 2) *ctr_out = (uint32_t)v;
        } else if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            if (field == 1) { strip_05(buf + pos, (size_t)blen, rat_pub); got_rat = 1; }
            else if (field == 4) { *ct_out = buf + pos; *ct_len_out = (size_t)blen; got_ct = 1; }
            pos += (size_t)blen;
        } else {
            return -1;
        }
    }
    return (got_rat && got_ct) ? 0 : -1;
}

int signal_decrypt_msg(wa_signal_session_t *sess,
                       const noise_keypair_t *our_ident,
                       const uint8_t *pkt, size_t pkt_len,
                       uint8_t **pt_out, size_t *pt_len) {
    if (pkt_len < 10 || (pkt[0] & 0x0F) != 3) return -1;
    size_t body_len = pkt_len - 8;
    const uint8_t *mac = pkt + body_len;

    uint8_t rat_pub[32];
    uint32_t ctr = 0;
    const uint8_t *ct = NULL;
    size_t ct_len = 0;
    if (parse_signal_msg_pb(pkt + 1, body_len - 1, rat_pub, &ctr, &ct, &ct_len) != 0)
        return -1;

    if (!sess->has_recv_ratchet || memcmp(sess->recv_ratchet_pub, rat_pub, 32) != 0) {
        uint8_t dh[32], okm[64];
        if (noise_x25519_dh(sess->send_ratchet.priv, rat_pub, dh) != 0) return -1;
        if (signal_hkdf_info(sess->root_key, 32, dh, 32, "WhisperRatchet", okm, 64) != 0) return -1;
        memcpy(sess->root_key, okm, 32);
        memcpy(sess->recv_chain, okm + 32, 32);
        memcpy(sess->recv_ratchet_pub, rat_pub, 32);
        sess->has_recv_ratchet = 1;
        sess->recv_n = 0;

        sess->prev_n = sess->send_n;
        sess->send_n = 0;
        if (noise_x25519_keygen(&sess->send_ratchet) != 0) return -1;
        if (noise_x25519_dh(sess->send_ratchet.priv, rat_pub, dh) != 0) return -1;
        if (signal_hkdf_info(sess->root_key, 32, dh, 32, "WhisperRatchet", okm, 64) != 0) return -1;
        memcpy(sess->root_key, okm, 32);
        memcpy(sess->send_chain, okm + 32, 32);
    }

    uint8_t ck[32], mk[32], iv[16];
    while (sess->recv_n <= ctr) {
        if (chain_step(sess->recv_chain, ck, mk, iv) != 0) return -1;
        sess->recv_n++;
    }

    uint8_t exp_mac[8];
    compute_signal_mac(mk, sess->remote_ident, our_ident->pub, pkt, body_len, exp_mac);
    if (CRYPTO_memcmp(mac, exp_mac, 8) != 0) return -1;

    sess->pending_pkmsg = 0;
    return aes_cbc_decrypt(ck, iv, ct, ct_len, pt_out, pt_len);
}

int signal_decrypt_pkmsg(wa_signal_session_t *sess,
                         const noise_keypair_t *our_ident,
                         const noise_keypair_t *our_skey,
                         const wa_prekey_t *prekeys, size_t prekey_count,
                         const uint8_t *pkt, size_t pkt_len,
                         uint8_t **pt_out, size_t *pt_len) {
    if (pkt_len < 2 || (pkt[0] & 0x0F) != 3) return -1;
    const uint8_t *buf = pkt + 1;
    size_t len = pkt_len - 1, pos = 0;

    int has_pk = 0;
    uint32_t pk_id = 0;
    uint8_t base_pub[32] = {0}, ident_pub[32] = {0};
    const uint8_t *inner = NULL;
    size_t inner_len = 0;

    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 0) {
            uint64_t v = 0;
            if (pb_read_varint(buf, len, &pos, &v) != 0) return -1;
            if (field == 1) { pk_id = (uint32_t)v; has_pk = 1; }
        } else if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            if (field == 2) strip_05(buf + pos, (size_t)blen, base_pub);
            else if (field == 3) strip_05(buf + pos, (size_t)blen, ident_pub);
            else if (field == 4) { inner = buf + pos; inner_len = (size_t)blen; }
            pos += (size_t)blen;
        } else {
            return -1;
        }
    }
    if (!inner) return -1;

    const wa_prekey_t *found_pk = NULL;
    if (has_pk) {
        for (size_t i = 0; i < prekey_count; ++i) {
            if (prekeys[i].id == pk_id) { found_pk = &prekeys[i]; break; }
        }
        if (!found_pk) return -1;
    }

    uint8_t master[32 + 32 * 4];
    memset(master, 0xFF, 32);
    size_t mlen = 32;
    if (noise_x25519_dh(our_skey->priv, ident_pub, master + mlen) != 0) return -1;
    mlen += 32;
    if (noise_x25519_dh(our_ident->priv, base_pub, master + mlen) != 0) return -1;
    mlen += 32;
    if (noise_x25519_dh(our_skey->priv, base_pub, master + mlen) != 0) return -1;
    mlen += 32;
    if (found_pk) {
        if (noise_x25519_dh(found_pk->kp.priv, base_pub, master + mlen) != 0) return -1;
        mlen += 32;
    }

    uint8_t okm[64];
    if (signal_hkdf_info(NULL, 0, master, mlen, "WhisperText", okm, 64) != 0) return -1;

    memset(sess, 0, sizeof(*sess));
    memcpy(sess->root_key, okm, 32);
    memcpy(sess->send_ratchet.priv, our_skey->priv, 32);
    memcpy(sess->send_ratchet.pub, our_skey->pub, 32);
    memcpy(sess->remote_ident, ident_pub, 32);

    return signal_decrypt_msg(sess, our_ident, inner, inner_len, pt_out, pt_len);
}

int signal_encode_text_msg(const char *text, uint8_t **out, size_t *out_len) {
    pb_buf_t b;
    pb_buf_init(&b);
    if (pb_write_string(&b, 1, text) != 0) { pb_buf_free(&b); return -1; }
    uint8_t pad = 0x01;
    if (pb_buf_append(&b, &pad, 1) != 0) { pb_buf_free(&b); return -1; }
    *out = b.data;
    *out_len = b.len;
    return 0;
}

static int decode_msg_pb(const uint8_t *buf, size_t len, char *out, size_t cap) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 0) {
            uint64_t v = 0;
            if (pb_read_varint(buf, len, &pos, &v) != 0) return -1;
        } else if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos;
            pos += (size_t)blen;
            if (field == 1) {
                size_t n = (size_t)blen < cap - 1 ? (size_t)blen : cap - 1;
                memcpy(out, p, n);
                out[n] = '\0';
                return 0;
            } else if (field == 6) {
                if (decode_msg_pb(p, (size_t)blen, out, cap) == 0) return 0;
            } else if (field == 31) {
                /* DeviceSentMessage: field 2 is Message */
                size_t ipos = 0;
                while (ipos < (size_t)blen) {
                    uint64_t itag = 0;
                    if (pb_read_varint(p, (size_t)blen, &ipos, &itag) != 0) break;
                    uint32_t ifield = (uint32_t)(itag >> 3);
                    uint8_t iwire = (uint8_t)(itag & 7);
                    if (iwire == 2) {
                        uint64_t ilen = 0;
                        if (pb_read_varint(p, (size_t)blen, &ipos, &ilen) != 0 || ipos + ilen > (size_t)blen) break;
                        if (ifield == 2 && decode_msg_pb(p + ipos, (size_t)ilen, out, cap) == 0) return 0;
                        ipos += (size_t)ilen;
                    } else if (iwire == 0) {
                        uint64_t iv = 0;
                        if (pb_read_varint(p, (size_t)blen, &ipos, &iv) != 0) break;
                    } else break;
                }
            }
        } else {
            return -1;
        }
    }
    return -1;
}

int signal_decode_msg_pb_raw(const uint8_t *buf, size_t len, char *out, size_t cap) {
    return decode_msg_pb(buf, len, out, cap);
}

int signal_decode_text_msg(const uint8_t *buf, size_t len, char *out, size_t cap) {
    if (len == 0 || cap == 0) return -1;
    uint8_t pad = buf[len - 1];
    size_t unpadded = (pad >= 1 && pad <= 16 && pad <= len) ? (len - pad) : len;
    return decode_msg_pb(buf, unpadded, out, cap);
}

static int skip_pb_field(const uint8_t *buf, size_t len, size_t *pos, uint8_t wire) {
    if (wire == 0) { uint64_t v = 0; return pb_read_varint(buf, len, pos, &v); }
    if (wire == 1) { if (*pos + 8 > len) return -1; *pos += 8; return 0; }
    if (wire == 2) {
        uint64_t blen = 0;
        if (pb_read_varint(buf, len, pos, &blen) != 0 || *pos + blen > len) return -1;
        *pos += (size_t)blen;
        return 0;
    }
    if (wire == 5) { if (*pos + 4 > len) return -1; *pos += 4; return 0; }
    return -1;
}

static int parse_hist_notif_pb(const uint8_t *buf, size_t len, wa_history_notif_t *out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos;
            pos += (size_t)blen;
            if (field == 5) {
                size_t n = (size_t)blen < sizeof(out->direct_path) - 1 ? (size_t)blen : sizeof(out->direct_path) - 1;
                memcpy(out->direct_path, p, n);
                out->direct_path[n] = '\0';
            } else if (field == 3 && blen == 32) {
                memcpy(out->media_key, p, 32);
                out->has_key = 1;
            } else if (field == 11 && blen > 0 && !out->inline_payload) {
                out->inline_payload = malloc((size_t)blen);
                if (out->inline_payload) {
                    memcpy(out->inline_payload, p, (size_t)blen);
                    out->inline_len = (size_t)blen;
                }
            }
        } else if (skip_pb_field(buf, len, &pos, wire) != 0) return -1;
    }
    return ((out->inline_payload && out->inline_len > 0) ||
            (out->direct_path[0] && out->has_key)) ? 0 : -1;
}

static int find_hist_in_proto_msg(const uint8_t *buf, size_t len, wa_history_notif_t *out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos;
            pos += (size_t)blen;
            if (field == 6 && parse_hist_notif_pb(p, (size_t)blen, out) == 0) return 0;
        } else if (skip_pb_field(buf, len, &pos, wire) != 0) return -1;
    }
    return -1;
}

static int extract_hist_from_msg(const uint8_t *buf, size_t len, wa_history_notif_t *out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            const uint8_t *p = buf + pos;
            pos += (size_t)blen;
            if (field == 12 && find_hist_in_proto_msg(p, (size_t)blen, out) == 0) return 0;
            if (field == 31) {
                size_t ipos = 0;
                while (ipos < (size_t)blen) {
                    uint64_t itag = 0;
                    if (pb_read_varint(p, (size_t)blen, &ipos, &itag) != 0) break;
                    uint32_t ifield = (uint32_t)(itag >> 3);
                    uint8_t iwire = (uint8_t)(itag & 7);
                    if (iwire == 2) {
                        uint64_t ilen = 0;
                        if (pb_read_varint(p, (size_t)blen, &ipos, &ilen) != 0 || ipos + ilen > (size_t)blen) break;
                        if (ifield == 2 && extract_hist_from_msg(p + ipos, (size_t)ilen, out) == 0) return 0;
                        ipos += (size_t)ilen;
                    } else if (skip_pb_field(p, (size_t)blen, &ipos, iwire) != 0) break;
                }
            }
        } else if (skip_pb_field(buf, len, &pos, wire) != 0) return -1;
    }
    return -1;
}

int signal_extract_history_notif(const uint8_t *buf, size_t len, wa_history_notif_t *out) {
    if (!out || len == 0) return -1;
    memset(out, 0, sizeof(*out));
    uint8_t pad = buf[len - 1];
    size_t unpadded = (pad >= 1 && pad <= 16 && pad <= len) ? (len - pad) : len;
    return extract_hist_from_msg(buf, unpadded, out);
}

int signal_decrypt_media(const uint8_t *enc, size_t enc_len, const uint8_t media_key[32],
                         const char *info, uint8_t **pt_out, size_t *pt_len) {
    if (!enc || enc_len <= 10 || !media_key || !info) return -1;
    uint8_t okm[112];
    if (signal_hkdf_info(NULL, 0, media_key, 32, info, okm, sizeof(okm)) != 0) return -1;
    const uint8_t *iv = okm;
    const uint8_t *cipher_key = okm + 16;
    const uint8_t *mac_key = okm + 48;

    size_t ct_len = enc_len - 10;
    uint8_t *mac_buf = malloc(16 + ct_len);
    if (!mac_buf) return -1;
    memcpy(mac_buf, iv, 16);
    memcpy(mac_buf + 16, enc, ct_len);
    uint8_t mac[32];
    unsigned int mlen = 0;
    int ok = HMAC(EVP_sha256(), mac_key, 32, mac_buf, 16 + ct_len, mac, &mlen) != NULL;
    free(mac_buf);
    if (!ok || CRYPTO_memcmp(mac, enc + ct_len, 10) != 0) return -1;

    return aes_cbc_decrypt(cipher_key, iv, enc, ct_len, pt_out, pt_len);
}
