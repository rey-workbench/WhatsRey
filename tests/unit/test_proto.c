#include "proto/protobuf/pb.h"
#include "proto/wabinary/wabinary.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

void test_pb_roundtrip(void) {
    uint8_t eph[32];
    for (int i = 0; i < 32; ++i) eph[i] = (uint8_t)(i + 1);

    pb_buf_t out;
    pb_buf_init(&out);
    assert(pb_encode_client_hello(eph, &out) == 0);
    assert(out.len == 36 && out.data[0] == 0x12 && out.data[1] == 34);
    assert(out.data[2] == 0x0A && out.data[3] == 32 && memcmp(out.data + 4, eph, 32) == 0);
    pb_buf_free(&out);

    wa_reg_data_t reg = {.reg_id = 123456, .skey_id = 42};
    memset(reg.identity_pub, 0xAA, 32);
    memset(reg.skey_pub, 0xBB, 32);
    memset(reg.skey_sig, 0xCC, 64);

    pb_buf_t pay;
    pb_buf_init(&pay);
    assert(pb_encode_client_payload_reg(&reg, &pay) == 0);
    assert(pay.len > 150);
    pb_buf_free(&pay);
}

void test_login_and_adv_pb(void) {
    pb_buf_t login;
    pb_buf_init(&login);
    assert(pb_encode_client_payload_login(6281234567890ULL, 12, &login) == 0);
    assert(login.len > 40);
    pb_buf_free(&login);

    uint8_t details[16] = {1, 2, 3, 4}, sig_key[32] = {5}, acc_sig[64] = {6}, dev_sig[64] = {7};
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

void test_wabinary_roundtrip(void) {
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
    assert(dref != NULL && dref->content_len == strlen(ref_val));
    assert(memcmp(dref->content, ref_val, strlen(ref_val)) == 0);

    free(enc);
    wa_node_free(iq);
    wa_node_free(dec);
}
