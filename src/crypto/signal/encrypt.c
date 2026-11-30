#include "internal.h"
#include "proto/protobuf/pb.h"

#include <stdlib.h>
#include <string.h>

int signal_encrypt(wa_signal_session_t *sess,
                   const noise_keypair_t *our_ident,
                   uint32_t our_reg_id,
                   const uint8_t *pt, size_t pt_len,
                   uint8_t **out, size_t *out_len,
                   int *is_pkmsg_out) {
    uint8_t ck[32], mk[32], iv[16], *ct = NULL;
    size_t ct_len = 0;
    if (sig_chain_step(sess->send_chain, ck, mk, iv) != 0) return -1;
    if (sig_aes_cbc_encrypt(ck, iv, pt, pt_len, &ct, &ct_len) != 0) return -1;

    uint8_t rat33[33], ver = 0x33, mac8[8];
    rat33[0] = 0x05;
    memcpy(rat33 + 1, sess->send_ratchet.pub, 32);

    pb_buf_t msg_pb, wire_msg;
    pb_buf_init(&msg_pb); pb_buf_init(&wire_msg);
    pb_write_bytes(&msg_pb, 1, rat33, 33);
    pb_write_u32(&msg_pb, 2, sess->send_n++);
    pb_write_u32(&msg_pb, 3, sess->prev_n);
    pb_write_bytes(&msg_pb, 4, ct, ct_len);
    free(ct);

    pb_buf_append(&wire_msg, &ver, 1);
    pb_buf_append(&wire_msg, msg_pb.data, msg_pb.len);
    pb_buf_free(&msg_pb);
    sig_compute_mac(mk, our_ident->pub, sess->remote_ident, wire_msg.data, wire_msg.len, mac8);
    pb_buf_append(&wire_msg, mac8, 8);

    if (!sess->pending_pkmsg) {
        *out = wire_msg.data; *out_len = wire_msg.len; *is_pkmsg_out = 0;
        return 0;
    }

    uint8_t base33[33], id33[33];
    base33[0] = 0x05; memcpy(base33 + 1, sess->base_pub, 32);
    id33[0] = 0x05;   memcpy(id33 + 1, our_ident->pub, 32);

    pb_buf_t pk_pb, pk_wire;
    pb_buf_init(&pk_pb); pb_buf_init(&pk_wire);
    if (sess->has_remote_prekey) pb_write_u32(&pk_pb, 1, sess->remote_prekey_id);
    pb_write_bytes(&pk_pb, 2, base33, 33);
    pb_write_bytes(&pk_pb, 3, id33, 33);
    pb_write_bytes(&pk_pb, 4, wire_msg.data, wire_msg.len);
    pb_write_u32(&pk_pb, 5, our_reg_id);
    pb_write_u32(&pk_pb, 6, sess->remote_skey_id);
    pb_buf_free(&wire_msg);

    pb_buf_append(&pk_wire, &ver, 1);
    pb_buf_append(&pk_wire, pk_pb.data, pk_pb.len);
    pb_buf_free(&pk_pb);

    *out = pk_wire.data; *out_len = pk_wire.len; *is_pkmsg_out = 1;
    return 0;
}
