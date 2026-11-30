#include "sig_internal.h"

#include <string.h>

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

    uint8_t okm[64], dh_rat[32], rat_okm[64];
    if (signal_hkdf_info(NULL, 0, master, mlen, "WhisperText", okm, 64) != 0) return -1;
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
