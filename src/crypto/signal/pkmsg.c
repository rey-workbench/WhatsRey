#include "internal.h"
#include "proto/protobuf/pb.h"

#include <string.h>

int signal_decrypt_pkmsg(wa_signal_session_t *sess,
                         const noise_keypair_t *our_ident,
                         const noise_keypair_t *our_skey,
                         const wa_prekey_t *prekeys, size_t prekey_count,
                         const uint8_t *pkt, size_t pkt_len,
                         uint8_t **pt_out, size_t *pt_len) {
    if (pkt_len < 2 || (pkt[0] & 0x0F) != 3) return -1;
    const uint8_t *buf = pkt + 1, *inner = NULL;
    size_t len = pkt_len - 1, pos = 0, inner_len = 0;
    int has_pk = 0;
    uint32_t pk_id = 0;
    uint8_t base_pub[32] = {0}, ident_pub[32] = {0};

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
            if (field == 2) sig_strip_05(buf + pos, (size_t)blen, base_pub);
            else if (field == 3) sig_strip_05(buf + pos, (size_t)blen, ident_pub);
            else if (field == 4) { inner = buf + pos; inner_len = (size_t)blen; }
            pos += (size_t)blen;
        } else return -1;
    }
    if (!inner) return -1;

    const wa_prekey_t *found_pk = NULL;
    if (has_pk) {
        for (size_t i = 0; i < prekey_count; ++i)
            if (prekeys[i].id == pk_id) { found_pk = &prekeys[i]; break; }
        if (!found_pk) return -1;
    }

    uint8_t master[32 + 32 * 4], okm[64];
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
    if (signal_hkdf_info(NULL, 0, master, mlen, "WhisperText", okm, 64) != 0) return -1;

    memset(sess, 0, sizeof(*sess));
    memcpy(sess->root_key, okm, 32);
    memcpy(sess->send_ratchet.priv, our_skey->priv, 32);
    memcpy(sess->send_ratchet.pub, our_skey->pub, 32);
    memcpy(sess->remote_ident, ident_pub, 32);
    return signal_decrypt_msg(sess, our_ident, inner, inner_len, pt_out, pt_len);
}
