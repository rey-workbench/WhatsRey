#include "crypto/signal/signal.h"
#include "proto/wabinary/wabinary.h"
#include "store/store.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Local E2E: Signal encrypt -> WABinary node encode/decode -> Signal decrypt -> Store persist */
static void test_e2e_message_pipeline(void) {
    setenv("XDG_DATA_HOME", "/tmp/wa_baileys_e2e", 1);
    store_init();
    store_clear();

    noise_keypair_t alice_id, bob_id, bob_skey;
    wa_prekey_t bob_pk = {.id = 1};
    assert(noise_x25519_keygen(&alice_id) == 0);
    assert(noise_x25519_keygen(&bob_id) == 0);
    assert(noise_x25519_keygen(&bob_skey) == 0);
    assert(noise_x25519_keygen(&bob_pk.kp) == 0);

    wa_signal_session_t alice_sig, bob_sig;
    assert(signal_init_outbound(&alice_sig, &alice_id, 1001, bob_id.pub,
                                1, bob_skey.pub, 1, bob_pk.id, bob_pk.kp.pub) == 0);

    uint8_t *pt = NULL, *ct = NULL;
    size_t pt_len = 0, ct_len = 0;
    int is_pk = 0;
    assert(signal_encode_text_msg("e2e payload ok", &pt, &pt_len) == 0);
    assert(signal_encrypt(&alice_sig, &alice_id, 1000, pt, pt_len, &ct, &ct_len, &is_pk) == 0);
    free(pt);

    wa_node_t *tx = wa_node_new("message");
    wa_node_set_attr(tx, "from", "628111@s.whatsapp.net");
    wa_node_set_attr(tx, "id", "E2E_1");
    wa_node_t *enc = wa_node_new("enc");
    wa_node_set_attr(enc, "type", is_pk ? "pkmsg" : "msg");
    enc->content = ct;
    enc->content_len = ct_len;
    wa_node_add_child(tx, enc);

    uint8_t *wire = NULL;
    size_t wire_len = 0;
    assert(wa_node_encode(tx, &wire, &wire_len) == 0);
    wa_node_free(tx);

    wa_node_t *rx = NULL;
    assert(wa_node_decode(wire, wire_len, &rx) == 0);
    free(wire);

    const wa_node_t *rx_enc = wa_node_find_child(rx, "enc");
    assert(rx_enc != NULL && strcmp(wa_node_get_attr(rx_enc, "type"), "pkmsg") == 0);

    uint8_t *dec = NULL;
    size_t dec_len = 0;
    assert(signal_decrypt_pkmsg(&bob_sig, &bob_id, &bob_skey, &bob_pk, 1,
                                rx_enc->content, rx_enc->content_len, &dec, &dec_len) == 0);
    char text[64];
    assert(signal_decode_text_msg(dec, dec_len, text, sizeof(text)) == 0);
    assert(strcmp(text, "e2e payload ok") == 0);
    free(dec);

    store_add_message(wa_node_get_attr(rx, "from"), 0, 1700000100, text);
    wa_chat_msg_t msgs[4];
    assert(store_get_messages("628111@s.whatsapp.net", msgs, 4) == 1);
    assert(strcmp(msgs[0].text, "e2e payload ok") == 0);

    wa_node_free(rx);
    store_clear();
}

int main(void) {
    test_e2e_message_pipeline();
    printf("e2e tests passed!\n");
    return 0;
}
