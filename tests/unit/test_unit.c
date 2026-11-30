#include "crypto/noise.h"
#include "crypto/signal_wa.h"
#include "proto/pb.h"
#include "proto/wabinary.h"

#include <assert.h>
#include <openssl/evp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_pb_roundtrip(void) {
    uint8_t eph[32];
    for (int i = 0; i < 32; ++i) eph[i] = (uint8_t)(i + 1);

    pb_buf_t out;
    pb_buf_init(&out);
    assert(pb_encode_client_hello(eph, &out) == 0);
    assert(out.len == 36);
    assert(out.data[0] == 0x12);
    assert(out.data[1] == 34);
    assert(out.data[2] == 0x0A);
    assert(out.data[3] == 32);
    assert(memcmp(out.data + 4, eph, 32) == 0);
    pb_buf_free(&out);

    wa_reg_data_t reg = {0};
    reg.reg_id = 123456;
    reg.skey_id = 42;
    memset(reg.identity_pub, 0xAA, 32);
    memset(reg.skey_pub, 0xBB, 32);
    memset(reg.skey_sig, 0xCC, 64);

    pb_buf_t pay;
    pb_buf_init(&pay);
    assert(pb_encode_client_payload_reg(&reg, &pay) == 0);
    assert(pay.len > 150);
    pb_buf_free(&pay);
}

static void test_login_and_adv_pb(void) {
    pb_buf_t login;
    pb_buf_init(&login);
    assert(pb_encode_client_payload_login(6281234567890ULL, 12, &login) == 0);
    assert(login.len > 40);
    pb_buf_free(&login);

    uint8_t details[16] = {1, 2, 3, 4};
    uint8_t sig_key[32] = {5};
    uint8_t acc_sig[64] = {6};
    uint8_t dev_sig[64] = {7};
    wa_adv_signed_t in = {
        .details = details, .details_len = sizeof(details),
        .account_sig_key = sig_key, .account_sig_key_len = sizeof(sig_key),
        .account_sig = acc_sig, .account_sig_len = sizeof(acc_sig)
    };
    pb_buf_t out;
    pb_buf_init(&out);
    assert(pb_encode_adv_signed_reply(&in, dev_sig, &out) == 0);
    assert(out.len > 140);
    pb_buf_free(&out);
}

static void test_wabinary_roundtrip(void) {
    wa_node_t *iq = wa_node_new("iq");
    assert(iq != NULL);
    assert(wa_node_set_attr(iq, "type", "set") == 0);
    assert(wa_node_set_attr(iq, "id", "12345") == 0);
    assert(wa_node_set_attr(iq, "xmlns", "md") == 0);

    wa_node_t *pd = wa_node_new("pair-device");
    wa_node_t *ref = wa_node_new("ref");
    const char *ref_val = "2@dummy-ref-token";
    ref->content = malloc(strlen(ref_val));
    memcpy(ref->content, ref_val, strlen(ref_val));
    ref->content_len = strlen(ref_val);
    wa_node_add_child(pd, ref);
    wa_node_add_child(iq, pd);

    uint8_t *enc = NULL;
    size_t elen = 0;
    assert(wa_node_encode(iq, &enc, &elen) == 0);

    wa_node_t *dec = NULL;
    assert(wa_node_decode(enc, elen, &dec) == 0);
    assert(strcmp(dec->tag, "iq") == 0);
    assert(strcmp(wa_node_get_attr(dec, "type"), "set") == 0);
    assert(strcmp(wa_node_get_attr(dec, "id"), "12345") == 0);

    const wa_node_t *dpd = wa_node_find_child(dec, "pair-device");
    assert(dpd != NULL);
    const wa_node_t *dref = wa_node_find_child(dpd, "ref");
    assert(dref != NULL);
    assert(dref->content_len == strlen(ref_val));
    assert(memcmp(dref->content, ref_val, strlen(ref_val)) == 0);

    free(enc);
    wa_node_free(iq);
    wa_node_free(dec);
}

static void test_noise_crypto(void) {
    noise_keypair_t alice, bob;
    assert(noise_x25519_keygen(&alice) == 0);
    assert(noise_x25519_keygen(&bob) == 0);

    uint8_t s1[32], s2[32];
    assert(noise_x25519_dh(alice.priv, bob.pub, s1) == 0);
    assert(noise_x25519_dh(bob.priv, alice.pub, s2) == 0);
    assert(memcmp(s1, s2, 32) == 0);

    noise_ctx_t sender, receiver;
    noise_init(&sender);
    noise_init(&receiver);
    assert(noise_mix_key(&sender, s1, 32) == 0);
    assert(noise_mix_key(&receiver, s2, 32) == 0);

    const char *msg = "hello whatsapp noise";
    uint8_t ct[64], pt[64];
    size_t mlen = strlen(msg);
    assert(noise_encrypt_and_hash(&sender, (const uint8_t *)msg, mlen, ct) == 0);
    assert(noise_decrypt_and_hash(&receiver, ct, mlen + 16, pt) == 0);
    assert(memcmp(pt, msg, mlen) == 0);
    assert(memcmp(sender.hash, receiver.hash, 32) == 0);

    assert(noise_finish_init(&sender) == 0);
    assert(noise_finish_init(&receiver) == 0);
    assert(memcmp(sender.enc_key, receiver.enc_key, 32) == 0);
    assert(memcmp(sender.dec_key, receiver.dec_key, 32) == 0);
}

static void test_xeddsa_verify(void) {
    noise_keypair_t ident, skey;
    assert(noise_x25519_keygen(&ident) == 0);
    assert(noise_x25519_keygen(&skey) == 0);

    uint8_t msg[33];
    msg[0] = 0x05;
    memcpy(msg + 1, skey.pub, 32);

    uint8_t sig[64], ed_pub[32];
    assert(noise_xeddsa_sign(ident.priv, msg, sizeof(msg), sig) == 0);
    assert(noise_xeddsa_ed_pubkey(ident.priv, ed_pub) == 0);

    EVP_PKEY *pkey = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, ed_pub, 32);
    assert(pkey != NULL);
    EVP_MD_CTX *mctx = EVP_MD_CTX_new();
    assert(mctx != NULL);
    assert(EVP_DigestVerifyInit(mctx, NULL, NULL, NULL, pkey) == 1);
    assert(EVP_DigestVerify(mctx, sig, sizeof(sig), msg, sizeof(msg)) == 1);
    EVP_MD_CTX_free(mctx);
    EVP_PKEY_free(pkey);
}

static void test_signal_roundtrip(void) {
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

static void test_history_notif_extract(void) {
    pb_buf_t hsn, pmsg, msg;
    pb_buf_init(&hsn); pb_buf_init(&pmsg); pb_buf_init(&msg);
    uint8_t key[32];
    for (int i = 0; i < 32; ++i) key[i] = (uint8_t)(i + 0x10);
    assert(pb_write_string(&hsn, 3, "/v/t62.123-4/hist.enc") == 0);
    assert(pb_write_bytes(&hsn, 4, key, 32) == 0);
    assert(pb_write_bytes(&pmsg, 9, hsn.data, hsn.len) == 0);
    assert(pb_write_bytes(&msg, 12, pmsg.data, pmsg.len) == 0);
    uint8_t pad = 0x01;
    assert(pb_buf_append(&msg, &pad, 1) == 0);

    wa_history_notif_t out;
    assert(signal_extract_history_notif(msg.data, msg.len, &out) == 0);
    assert(strcmp(out.direct_path, "/v/t62.123-4/hist.enc") == 0);
    assert(memcmp(out.media_key, key, 32) == 0);
    pb_buf_free(&hsn); pb_buf_free(&pmsg); pb_buf_free(&msg);
}

int main(void) {
    test_pb_roundtrip();
    test_login_and_adv_pb();
    test_wabinary_roundtrip();
    test_noise_crypto();
    test_xeddsa_verify();
    test_signal_roundtrip();
    test_history_notif_extract();
    printf("unit tests passed!\n");
    return 0;
}
