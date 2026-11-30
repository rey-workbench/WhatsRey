#include "internal.h"
#include "proto/protobuf/pb.h"

#include <openssl/crypto.h>
#include <string.h>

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
            if (field == 1) { sig_strip_05(buf + pos, (size_t)blen, rat_pub); got_rat = 1; }
            else if (field == 4) { *ct_out = buf + pos; *ct_len_out = (size_t)blen; got_ct = 1; }
            pos += (size_t)blen;
        } else return -1;
    }
    return (got_rat && got_ct) ? 0 : -1;
}

int signal_decrypt_msg(wa_signal_session_t *sess,
                       const noise_keypair_t *our_ident,
                       const uint8_t *pkt, size_t pkt_len,
                       uint8_t **pt_out, size_t *pt_len) {
    if (pkt_len < 10 || (pkt[0] & 0x0F) != 3) return -1;
    size_t body_len = pkt_len - 8, ct_len = 0;
    const uint8_t *mac = pkt + body_len, *ct = NULL;
    uint8_t rat_pub[32];
    uint32_t ctr = 0;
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

    uint8_t ck[32], mk[32], iv[16], exp_mac[8];
    while (sess->recv_n <= ctr) {
        if (sig_chain_step(sess->recv_chain, ck, mk, iv) != 0) return -1;
        sess->recv_n++;
    }
    sig_compute_mac(mk, sess->remote_ident, our_ident->pub, pkt, body_len, exp_mac);
    if (CRYPTO_memcmp(mac, exp_mac, 8) != 0) return -1;

    sess->pending_pkmsg = 0;
    return signal_aes_cbc_decrypt(ck, iv, ct, ct_len, pt_out, pt_len);
}
