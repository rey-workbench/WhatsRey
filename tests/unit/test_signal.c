#include "crypto/signal/signal.h"
#include "crypto/signal/sender_key.h"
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
    wa_media_desc_t md;
    assert(signal_extract_media_msg(mpb, mlen, &md) == 0 && md.type == WA_MEDIA_PTT && strcmp(md.direct_path, "/v/x") == 0);
    free(dec); free(mpb); free(enc.enc_data);

    uint8_t abuf[512]; size_t alen = 0; int act = 0; char tid[64], arg[64];
    assert(signal_encode_action_msg(2, "6281@s.whatsapp.net", 1, "M9", "ok", abuf, sizeof(abuf), &alen) == 0);
    assert(signal_extract_msg_action(abuf, alen, &act, tid, sizeof(tid), arg, sizeof(arg)) == 0);
    assert(act == 2 && strcmp(tid, "M9") == 0 && strcmp(arg, "ok") == 0);

    wa_sender_key_t sk1, sk2; uint8_t *dpb = NULL, *sct = NULL, *spt = NULL; size_t dlen2 = 0, scl = 0, spl = 0;
    char gid[64];
    assert(signal_sk_keygen(&sk1) == 0 && signal_sk_encode_dist(&sk1, "123@g.us", &dpb, &dlen2) == 0);
    assert(signal_sk_parse_dist(dpb, dlen2, gid, sizeof(gid), &sk2) == 0 && strcmp(gid, "123@g.us") == 0);
    assert(signal_sk_encrypt(&sk1, (const uint8_t *)"grup", 4, &sct, &scl) == 0);
    assert(signal_sk_decrypt(&sk2, sct, scl, &spt, &spl) == 0 && spl == 4 && memcmp(spt, "grup", 4) == 0);
    free(dpb); free(sct); free(spt);
}
