#include "wa/internal.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>

void wa_request_pairing_code(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *phone) {
    if (!phone || !phone[0] || !sess) return;
    static const char B32[] = "123456789ABCDEFGHJKLMNPQRSTVWXYZ";
    uint8_t rnd[8], salt[32], iv[16], key[32], wrapped[80];
    char code[9], jid[96], fmt[16], lbuf[128];
    if (RAND_bytes(rnd, 8) != 1 || RAND_bytes(salt, 32) != 1 || RAND_bytes(iv, 16) != 1) return;
    for (int i = 0; i < 8; ++i) code[i] = B32[rnd[i] & 31];
    code[8] = '\0';
    PKCS5_PBKDF2_HMAC(code, 8, salt, 32, 131072, EVP_sha256(), 32, key);
    memcpy(wrapped, salt, 32); memcpy(wrapped + 32, iv, 16);
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new(); int outl = 0;
    if (ctx && EVP_EncryptInit_ex(ctx, EVP_aes_256_ctr(), NULL, key, iv) == 1)
        EVP_EncryptUpdate(ctx, wrapped + 48, &outl, sess->noise_kp.pub, 32);
    EVP_CIPHER_CTX_free(ctx);

    snprintf(jid, sizeof(jid), strchr(phone, '@') ? "%s" : "%s@s.whatsapp.net", phone);
    wa_node_t *iq = wa_node_new("iq"), *reg = wa_node_new("link_code_companion_reg");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "md"); wa_node_set_attr(iq, "id", "link_code_1");
    wa_node_set_attr(reg, "jid", jid); wa_node_set_attr(reg, "stage", "companion_hello");
    wa_node_set_attr(reg, "should_show_push_notification", "true");
    wa_node_add_child(reg, wa_make_bin_node("link_code_pairing_wrapped_companion_ephemeral_pub", wrapped, 80));
    wa_node_add_child(reg, wa_make_bin_node("companion_server_auth_key_pub", sess->noise_kp.pub, 32));
    wa_node_add_child(reg, wa_make_bin_node("companion_platform_id", (const uint8_t *)"1", 1));
    wa_node_add_child(reg, wa_make_bin_node("companion_platform_display", (const uint8_t *)"Chrome (Linux)", 14));
    wa_node_add_child(reg, wa_make_bin_node("link_code_pairing_nonce", (const uint8_t *)"0", 1));
    wa_node_add_child(iq, reg); wa_send_node(noise, ws, iq); wa_node_free(iq);

    snprintf(fmt, sizeof(fmt), "%.4s-%.4s", code, code + 4);
    snprintf(lbuf, sizeof(lbuf), "Pairing Code: %s", fmt);
    printf("[PAIR CODE] %s\n", fmt); fflush(stdout);
    wa_emit_state("PAIR_CODE", fmt); wa_emit_log(lbuf);
}
