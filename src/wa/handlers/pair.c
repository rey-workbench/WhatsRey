#include "wa/internal.h"

#include "proto/protobuf/pb.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void b64_encode(const uint8_t *in, size_t len, char *out, size_t out_cap) {
    if (out_cap < ((len + 2) / 3) * 4 + 1) { if (out_cap > 0) out[0] = '\0'; return; }
    int n = EVP_EncodeBlock((unsigned char *)out, in, (int)len);
    if (n >= 0 && (size_t)n < out_cap) out[n] = '\0';
}

void wa_handle_pair_device(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                           const wa_node_t *pd, const wa_session_t *sess) {
    const wa_node_t *ref = wa_node_find_child(pd, "ref");
    if (ref && ref->content && ref->content_len > 0) {
        char ref_str[256], n_b64[64], i_b64[64], a_b64[64], qr_full[512];
        size_t rlen = ref->content_len < sizeof(ref_str) - 1 ? ref->content_len : sizeof(ref_str) - 1;
        memcpy(ref_str, ref->content, rlen); ref_str[rlen] = '\0';
        b64_encode(sess->noise_kp.pub, 32, n_b64, sizeof(n_b64));
        b64_encode(sess->ident_kp.pub, 32, i_b64, sizeof(i_b64));
        b64_encode(sess->adv_secret, 32, a_b64, sizeof(a_b64));
        snprintf(qr_full, sizeof(qr_full), "%s,%s,%s,%s", ref_str, n_b64, i_b64, a_b64);
        printf("\n[QR PAYLOAD]\n%s\n\n", qr_full); fflush(stdout);
        wa_emit_state("PAIRING", NULL);
        wa_emit_qr(qr_full);
    }
    const char *iq_id = wa_node_get_attr(node, "id");
    if (iq_id) {
        wa_node_t *ack = wa_node_new("iq");
        wa_node_set_attr(ack, "to", "s.whatsapp.net"); wa_node_set_attr(ack, "type", "result");
        wa_node_set_attr(ack, "id", iq_id);
        wa_send_node(noise, ws, ack); wa_node_free(ack);
    }
}

void wa_handle_pair_success(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, wa_session_t *sess) {
    const wa_node_t *ps = wa_node_find_child(node, "pair-success");
    const wa_node_t *di = wa_node_find_child(ps, "device-identity"), *dev = wa_node_find_child(ps, "device");
    const char *iq_id = wa_node_get_attr(node, "id"), *jid = wa_node_get_attr(dev, "jid");
    if (!di || !di->content || !dev || !iq_id || !jid) return;

    wa_adv_hmac_t adv_hmac;
    if (pb_decode_adv_hmac(di->content, di->content_len, &adv_hmac) != 0) return;

    uint8_t calc_hmac[32], hosted_prefix[2] = {6, 5};
    unsigned int hlen = 0;
    size_t msg_len = (adv_hmac.account_type == 1 ? 2 : 0) + adv_hmac.details_len;
    uint8_t *hmsg = malloc(msg_len);
    if (!hmsg) return;
    if (adv_hmac.account_type == 1) { memcpy(hmsg, hosted_prefix, 2); memcpy(hmsg + 2, adv_hmac.details, adv_hmac.details_len); }
    else memcpy(hmsg, adv_hmac.details, adv_hmac.details_len);
    HMAC(EVP_sha256(), sess->adv_secret, 32, hmsg, msg_len, calc_hmac, &hlen);
    free(hmsg);
    if (adv_hmac.hmac_len != 32 || memcmp(calc_hmac, adv_hmac.hmac, 32) != 0) return;

    wa_adv_signed_t adv_signed;
    if (pb_decode_adv_signed(adv_hmac.details, adv_hmac.details_len, &adv_signed) != 0) return;
    uint32_t key_idx = 0;
    pb_decode_adv_key_index(adv_signed.details, adv_signed.details_len, &key_idx);

    size_t dlen = 2 + adv_signed.details_len + 32 + adv_signed.account_sig_key_len;
    uint8_t *dmsg = malloc(dlen), dev_sig[64];
    if (!dmsg) return;
    dmsg[0] = 6; dmsg[1] = 1;
    memcpy(dmsg + 2, adv_signed.details, adv_signed.details_len);
    memcpy(dmsg + 2 + adv_signed.details_len, sess->ident_kp.pub, 32);
    memcpy(dmsg + 2 + adv_signed.details_len + 32, adv_signed.account_sig_key, adv_signed.account_sig_key_len);
    int s_rc = noise_xeddsa_sign(sess->ident_kp.priv, dmsg, dlen, dev_sig);
    free(dmsg);
    if (s_rc != 0) return;

    pb_buf_t enc_acc, full_acc;
    pb_buf_init(&enc_acc); pb_buf_init(&full_acc);
    if (pb_encode_adv_signed_reply(&adv_signed, dev_sig, &enc_acc) != 0) { pb_buf_free(&enc_acc); return; }
    pb_write_bytes(&full_acc, 1, adv_signed.details, adv_signed.details_len);
    pb_write_bytes(&full_acc, 2, adv_signed.account_sig_key, adv_signed.account_sig_key_len);
    pb_write_bytes(&full_acc, 3, adv_signed.account_sig, adv_signed.account_sig_len);
    pb_write_bytes(&full_acc, 4, dev_sig, 64);
    session_save_adv_acc(full_acc.data, full_acc.len); pb_buf_free(&full_acc);

    wa_node_t *iq = wa_node_new("iq"), *pds = wa_node_new("pair-device-sign"), *di_out = wa_node_new("device-identity");
    char idx_str[16]; snprintf(idx_str, sizeof(idx_str), "%u", key_idx);
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "result");
    wa_node_set_attr(iq, "id", iq_id); wa_node_set_attr(di_out, "key-index", idx_str);
    di_out->content = enc_acc.data; di_out->content_len = enc_acc.len;
    wa_node_add_child(pds, di_out); wa_node_add_child(iq, pds);
    wa_send_node(noise, ws, iq); wa_node_free(iq);

    sess->username = strtoull(jid, NULL, 10);
    const char *colon = strchr(jid, ':');
    sess->device = colon ? (uint32_t)strtoul(colon + 1, NULL, 10) : 0;
    if (session_save(sess) == 0) {
        wa_emit_state("CONNECTED", jid); wa_emit_qr(""); wa_emit_log("pair-success: session saved");
    }
}
