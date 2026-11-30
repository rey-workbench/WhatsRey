#include "crypto/signal/signal.h"
#include "proto/protobuf/pb.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

void test_signal_roundtrip(void) {
    noise_keypair_t alice_id, bob_id, bob_skey;
    wa_prekey_t bob_pk = {.id = 7};
    assert(noise_x25519_keygen(&alice_id) == 0);
    assert(noise_x25519_keygen(&bob_id) == 0);
    assert(noise_x25519_keygen(&bob_skey) == 0);
    assert(noise_x25519_keygen(&bob_pk.kp) == 0);

    wa_signal_session_t alice_sess, bob_sess;
    assert(signal_init_outbound(&alice_sess, &alice_id, 2222, bob_id.pub,
                                1, bob_skey.pub, 1, bob_pk.id, bob_pk.kp.pub) == 0);

    uint8_t *pt1 = NULL, *ct1 = NULL, *dec1 = NULL;
    size_t pt1_len = 0, ct1_len = 0, dec1_len = 0;
    int is_pk = 0;
    assert(signal_encode_text_msg("halo bob", &pt1, &pt1_len) == 0);
    assert(signal_encrypt(&alice_sess, &alice_id, 1111, pt1, pt1_len, &ct1, &ct1_len, &is_pk) == 0);
    assert(is_pk == 1);

    assert(signal_decrypt_pkmsg(&bob_sess, &bob_id, &bob_skey, &bob_pk, 1, ct1, ct1_len, &dec1, &dec1_len) == 0);
    char out1[64];
    assert(signal_decode_text_msg(dec1, dec1_len, out1, sizeof(out1)) == 0);
    assert(strcmp(out1, "halo bob") == 0);
    free(pt1); free(ct1); free(dec1);

    uint8_t *pt2 = NULL, *ct2 = NULL, *dec2 = NULL;
    size_t pt2_len = 0, ct2_len = 0, dec2_len = 0;
    assert(signal_encode_text_msg("halo alice", &pt2, &pt2_len) == 0);
    assert(signal_encrypt(&bob_sess, &bob_id, 2222, pt2, pt2_len, &ct2, &ct2_len, &is_pk) == 0);
    assert(is_pk == 0);
    assert(signal_decrypt_msg(&alice_sess, &alice_id, ct2, ct2_len, &dec2, &dec2_len) == 0);
    char out2[64];
    assert(signal_decode_text_msg(dec2, dec2_len, out2, sizeof(out2)) == 0);
    assert(strcmp(out2, "halo alice") == 0);
    free(pt2); free(ct2); free(dec2);
}

void test_history_notif_extract(void) {
    pb_buf_t hsn, pmsg, msg;
    pb_buf_init(&hsn); pb_buf_init(&pmsg); pb_buf_init(&msg);
    uint8_t key[32];
    for (int i = 0; i < 32; ++i) key[i] = (uint8_t)(i + 0x10);
    assert(pb_write_bytes(&hsn, 3, key, 32) == 0);
    assert(pb_write_string(&hsn, 5, "/v/t62.123-4/hist.enc") == 0);
    assert(pb_write_bytes(&pmsg, 6, hsn.data, hsn.len) == 0);
    assert(pb_write_bytes(&msg, 12, pmsg.data, pmsg.len) == 0);
    uint8_t pad = 0x01;
    assert(pb_buf_append(&msg, &pad, 1) == 0);

    wa_history_notif_t out;
    assert(signal_extract_history_notif(msg.data, msg.len, &out) == 0);
    assert(strcmp(out.direct_path, "/v/t62.123-4/hist.enc") == 0);
    assert(memcmp(out.media_key, key, 32) == 0);
    pb_buf_free(&hsn); pb_buf_free(&pmsg); pb_buf_free(&msg);

    const uint8_t sample[] = "hello media bytes 12345";
    wa_media_enc_t enc;
    assert(signal_encrypt_media(sample, sizeof(sample), "WhatsApp Image Keys", &enc) == 0);
    uint8_t *dec = NULL, *mpb = NULL; size_t dlen = 0, mlen = 0;
    assert(signal_decrypt_media(enc.enc_data, enc.enc_len, enc.media_key, "WhatsApp Image Keys", &dec, &dlen) == 0);
    assert(dlen == sizeof(sample) && memcmp(dec, sample, dlen) == 0);
    assert(signal_encode_media_msg(WA_MEDIA_PTT, "https://mmg/x", "/v/x", "audio/ogg", "vn.ogg", NULL, 5, &enc, &mpb, &mlen) == 0);
    assert(mlen > 80);
    free(dec); free(mpb); free(enc.enc_data);
}
