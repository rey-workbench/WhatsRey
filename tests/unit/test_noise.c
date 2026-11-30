#include "crypto/noise/noise.h"

#include <assert.h>
#include <openssl/evp.h>
#include <string.h>

void test_noise_crypto(void) {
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

void test_xeddsa_verify(void) {
    noise_keypair_t ident, skey;
    assert(noise_x25519_keygen(&ident) == 0);
    assert(noise_x25519_keygen(&skey) == 0);

    uint8_t msg[33], sig[64], ed_pub[32];
    msg[0] = 0x05;
    memcpy(msg + 1, skey.pub, 32);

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
