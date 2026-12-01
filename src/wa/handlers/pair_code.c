#include "wa/internal.h"
#include "crypto/signal/signal.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>

static struct { int active; char code[9], jid[96]; noise_keypair_t eph_kp; } g_pc;

static void aes_ctr_32(const char *code, const uint8_t *salt, const uint8_t *iv,
                       const uint8_t *in, uint8_t *out) {
    uint8_t key[32];
    PKCS5_PBKDF2_HMAC(code, 8, salt, 32, 131072, EVP_sha256(), 32, key);
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new(); int ol = 0;
    if (c && EVP_EncryptInit_ex(c, EVP_aes_256_ctr(), NULL, key, iv) == 1)
        EVP_EncryptUpdate(c, out, &ol, in, 32);
    EVP_CIPHER_CTX_free(c); OPENSSL_cleanse(key, sizeof(key));
}

void wa_request_pairing_code(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess, const char *phone) {
    if (!phone || !phone[0] || !sess) return;
    static const char B32[] = "123456789ABCDEFGHJKLMNPQRSTVWXYZ";
    uint8_t rnd[8], salt[32], iv[16], wrapped[80];
    char code[9], digits[64], fmt[16];
    if (noise_x25519_keygen(&g_pc.eph_kp) != 0 ||
        RAND_bytes(rnd, 8) != 1 || RAND_bytes(salt, 32) != 1 || RAND_bytes(iv, 16) != 1) return;
    for (int i = 0; i < 8; ++i) code[i] = B32[rnd[i] & 31];
    code[8] = '\0';
    memcpy(wrapped, salt, 32); memcpy(wrapped + 32, iv, 16);
    aes_ctr_32(code, salt, iv, g_pc.eph_kp.pub, wrapped + 48);

    size_t di = 0;
    for (const char *p = phone; *p && di < sizeof(digits) - 1; ++p)
        if (*p >= '0' && *p <= '9') digits[di++] = *p;
    digits[di] = '\0';
    if (strchr(phone, '@')) snprintf(g_pc.jid, sizeof(g_pc.jid), "%s", phone);
    else if (digits[0] == '0') snprintf(g_pc.jid, sizeof(g_pc.jid), "62%s@s.whatsapp.net", digits + 1);
    else snprintf(g_pc.jid, sizeof(g_pc.jid), "%s@s.whatsapp.net", digits);
    memcpy(g_pc.code, code, 9);
    g_pc.active = 1;

    wa_node_t *iq = wa_node_new("iq"), *reg = wa_node_new("link_code_companion_reg");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "md"); wa_node_set_attr(iq, "id", "link_code_1");
    wa_node_set_attr(reg, "jid", g_pc.jid); wa_node_set_attr(reg, "stage", "companion_hello");
    wa_node_set_attr(reg, "should_show_push_notification", "true");
    wa_node_add_child(reg, wa_make_bin_node("link_code_pairing_wrapped_companion_ephemeral_pub", wrapped, 80));
    wa_node_add_child(reg, wa_make_bin_node("companion_server_auth_key_pub", sess->noise_kp.pub, 32));
    wa_node_add_child(reg, wa_make_bin_node("companion_platform_id", (const uint8_t *)"1", 1));
    wa_node_add_child(reg, wa_make_bin_node("companion_platform_display", (const uint8_t *)"Chrome (Linux)", 14));
    wa_node_add_child(reg, wa_make_bin_node("link_code_pairing_nonce", (const uint8_t *)"0", 1));
    wa_node_add_child(iq, reg); wa_send_node(noise, ws, iq); wa_node_free(iq);

    snprintf(fmt, sizeof(fmt), "%.4s-%.4s", code, code + 4);
    LOG_I("pair", "pairing code: %s (%s)", fmt, g_pc.jid);
    wa_emit_state("PAIR_CODE", fmt);
}

void wa_handle_link_code_notif(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node, wa_session_t *sess) {
    const wa_node_t *reg = wa_node_find_child(node, "link_code_companion_reg");
    const wa_node_t *ref = wa_node_find_child(reg, "link_code_pairing_ref");
    const wa_node_t *pid = wa_node_find_child(reg, "primary_identity_pub");
    const wa_node_t *peph = wa_node_find_child(reg, "link_code_pairing_wrapped_primary_ephemeral_pub");
    if (!g_pc.active || !ref || !ref->content || !pid || pid->content_len != 32 ||
        !peph || peph->content_len != 80) return;

    uint8_t prim_pub[32], comp_sh[32], id_sh[32], rnd[32], salt[32], iv[12], exp_k[32];
    uint8_t pt[96], bundle[156], id_pay[96];
    aes_ctr_32(g_pc.code, peph->content, peph->content + 32, peph->content + 48, prim_pub);
    if (noise_x25519_dh(g_pc.eph_kp.priv, prim_pub, comp_sh) != 0 ||
        RAND_bytes(rnd, 32) != 1 || RAND_bytes(salt, 32) != 1 || RAND_bytes(iv, 12) != 1) return;
    signal_hkdf_info(salt, 32, comp_sh, 32, "link_code_pairing_key_bundle_encryption_key", exp_k, 32);
    memcpy(pt, sess->ident_kp.pub, 32); memcpy(pt + 32, pid->content, 32); memcpy(pt + 64, rnd, 32);
    memcpy(bundle, salt, 32); memcpy(bundle + 32, iv, 12);

    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new(); int ol = 0, fl = 0;
    int ok = c && EVP_EncryptInit_ex(c, EVP_aes_256_gcm(), NULL, exp_k, iv) == 1 &&
             EVP_EncryptUpdate(c, bundle + 44, &ol, pt, 96) == 1 &&
             EVP_EncryptFinal_ex(c, bundle + 44 + ol, &fl) == 1 &&
             EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, 16, bundle + 140) == 1;
    EVP_CIPHER_CTX_free(c);
    if (!ok) return;

    if (noise_x25519_dh(sess->ident_kp.priv, pid->content, id_sh) != 0) return;
    memcpy(id_pay, comp_sh, 32); memcpy(id_pay + 32, id_sh, 32); memcpy(id_pay + 64, rnd, 32);
    signal_hkdf_info(NULL, 0, id_pay, 96, "adv_secret", sess->adv_secret, 32);

    wa_node_t *iq = wa_node_new("iq"), *out_reg = wa_node_new("link_code_companion_reg");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "md"); wa_node_set_attr(iq, "id", "link_code_2");
    wa_node_set_attr(out_reg, "jid", g_pc.jid); wa_node_set_attr(out_reg, "stage", "companion_finish");
    wa_node_add_child(out_reg, wa_make_bin_node("link_code_pairing_wrapped_key_bundle", bundle, 156));
    wa_node_add_child(out_reg, wa_make_bin_node("companion_identity_public", sess->ident_kp.pub, 32));
    wa_node_add_child(out_reg, wa_make_bin_node("link_code_pairing_ref", ref->content, ref->content_len));
    wa_node_add_child(iq, out_reg); wa_send_node(noise, ws, iq); wa_node_free(iq);
    LOG_I("pair", "sent companion_finish for %s", g_pc.jid);
    OPENSSL_cleanse(&g_pc, sizeof(g_pc));
}
