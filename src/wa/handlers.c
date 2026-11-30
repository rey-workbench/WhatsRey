#include "wa.h"

#include "proto/pb.h"
#include "store/store.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void b64_encode(const uint8_t *in, size_t len, char *out, size_t out_cap) {
    if (out_cap < ((len + 2) / 3) * 4 + 1) {
        if (out_cap > 0) out[0] = '\0';
        return;
    }
    int n = EVP_EncodeBlock((unsigned char *)out, in, (int)len);
    if (n >= 0 && (size_t)n < out_cap) out[n] = '\0';
}

static uint32_t read_be_u(const uint8_t *p, size_t len) {
    uint32_t v = 0;
    for (size_t i = 0; i < len && i < 4; ++i) v = (v << 8) | p[i];
    return v;
}

static void parse_jid_user_device(const char *jid, uint64_t *user_out, uint32_t *dev_out) {
    *user_out = strtoull(jid, NULL, 10);
    *dev_out = 0;
    const char *colon = strchr(jid, ':');
    if (colon) *dev_out = (uint32_t)strtoul(colon + 1, NULL, 10);
}

static void handle_pair_success(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                                wa_session_t *sess) {
    const wa_node_t *ps = wa_node_find_child(node, "pair-success");
    const wa_node_t *di = wa_node_find_child(ps, "device-identity");
    const wa_node_t *dev = wa_node_find_child(ps, "device");
    const char *iq_id = wa_node_get_attr(node, "id");
    const char *jid = wa_node_get_attr(dev, "jid");
    if (!di || !di->content || !dev || !iq_id || !jid) return;

    wa_adv_hmac_t adv_hmac;
    if (pb_decode_adv_hmac(di->content, di->content_len, &adv_hmac) != 0) return;

    uint8_t calc_hmac[32];
    unsigned int hlen = 0;
    uint8_t hosted_prefix[2] = {6, 5};
    size_t msg_len = (adv_hmac.account_type == 1 ? 2 : 0) + adv_hmac.details_len;
    uint8_t *hmsg = malloc(msg_len);
    if (!hmsg) return;
    if (adv_hmac.account_type == 1) {
        memcpy(hmsg, hosted_prefix, 2);
        memcpy(hmsg + 2, adv_hmac.details, adv_hmac.details_len);
    } else {
        memcpy(hmsg, adv_hmac.details, adv_hmac.details_len);
    }
    HMAC(EVP_sha256(), sess->adv_secret, 32, hmsg, msg_len, calc_hmac, &hlen);
    free(hmsg);
    if (adv_hmac.hmac_len != 32 || memcmp(calc_hmac, adv_hmac.hmac, 32) != 0) return;

    wa_adv_signed_t adv_signed;
    if (pb_decode_adv_signed(adv_hmac.details, adv_hmac.details_len, &adv_signed) != 0) return;

    uint32_t key_idx = 0;
    pb_decode_adv_key_index(adv_signed.details, adv_signed.details_len, &key_idx);

    size_t dlen = 2 + adv_signed.details_len + 32 + adv_signed.account_sig_key_len;
    uint8_t *dmsg = malloc(dlen);
    if (!dmsg) return;
    dmsg[0] = 6; dmsg[1] = 1;
    memcpy(dmsg + 2, adv_signed.details, adv_signed.details_len);
    memcpy(dmsg + 2 + adv_signed.details_len, sess->ident_kp.pub, 32);
    memcpy(dmsg + 2 + adv_signed.details_len + 32, adv_signed.account_sig_key,
           adv_signed.account_sig_key_len);

    uint8_t dev_sig[64];
    int s_rc = noise_xeddsa_sign(sess->ident_kp.priv, dmsg, dlen, dev_sig);
    free(dmsg);
    if (s_rc != 0) return;

    pb_buf_t enc_acc;
    pb_buf_init(&enc_acc);
    if (pb_encode_adv_signed_reply(&adv_signed, dev_sig, &enc_acc) != 0) {
        pb_buf_free(&enc_acc);
        return;
    }

    /* Save full ADVSignedDeviceIdentity (with accountSignatureKey) for pkmsg <device-identity> */
    pb_buf_t full_acc;
    pb_buf_init(&full_acc);
    pb_write_bytes(&full_acc, 1, adv_signed.details, adv_signed.details_len);
    pb_write_bytes(&full_acc, 2, adv_signed.account_sig_key, adv_signed.account_sig_key_len);
    pb_write_bytes(&full_acc, 3, adv_signed.account_sig, adv_signed.account_sig_len);
    pb_write_bytes(&full_acc, 4, dev_sig, 64);
    session_save_adv_acc(full_acc.data, full_acc.len);
    pb_buf_free(&full_acc);

    wa_node_t *iq = wa_node_new("iq");
    wa_node_t *pds = wa_node_new("pair-device-sign");
    wa_node_t *di_out = wa_node_new("device-identity");
    char idx_str[16];
    snprintf(idx_str, sizeof(idx_str), "%u", key_idx);

    wa_node_set_attr(iq, "to", "s.whatsapp.net");
    wa_node_set_attr(iq, "type", "result");
    wa_node_set_attr(iq, "id", iq_id);
    wa_node_set_attr(di_out, "key-index", idx_str);
    di_out->content = enc_acc.data;
    di_out->content_len = enc_acc.len;

    wa_node_add_child(pds, di_out);
    wa_node_add_child(iq, pds);
    wa_send_node(noise, ws, iq);
    wa_node_free(iq);

    parse_jid_user_device(jid, &sess->username, &sess->device);
    if (session_save(sess) == 0) {
        printf("\n[PAIR SUCCESS] jid=%s (saved to %s)\n\n", jid, WA_SESSION_FILE);
        wa_emit_state("CONNECTED", jid);
        wa_emit_qr("");
        wa_emit_log("pair-success: session saved");
    }
}

static void handle_getkey_result(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                                 const wa_session_t *sess) {
    if (!g_wa_pending.active) return;
    const wa_node_t *list = wa_node_find_child(node, "list");
    const wa_node_t *usr = wa_node_find_child(list, "user");
    if (!usr) { g_wa_pending.active = 0; return; }

    const wa_node_t *reg_n = wa_node_find_child(usr, "registration");
    const wa_node_t *id_n = wa_node_find_child(usr, "identity");
    const wa_node_t *skey_n = wa_node_find_child(usr, "skey");
    const wa_node_t *key_n = wa_node_find_child(usr, "key");
    const wa_node_t *sid_n = wa_node_find_child(skey_n, "id");
    const wa_node_t *sval_n = wa_node_find_child(skey_n, "value");
    if (!reg_n || !id_n || id_n->content_len < 32 || !sid_n || !sval_n || sval_n->content_len < 32) {
        g_wa_pending.active = 0;
        wa_emit_log("incomplete prekey bundle");
        return;
    }

    uint32_t r_reg = read_be_u(reg_n->content, reg_n->content_len);
    uint32_t r_sid = read_be_u(sid_n->content, sid_n->content_len);
    int has_pk = 0;
    uint32_t r_pkid = 0;
    uint8_t r_pkpub[32] = {0};
    if (key_n) {
        const wa_node_t *kid_n = wa_node_find_child(key_n, "id");
        const wa_node_t *kval_n = wa_node_find_child(key_n, "value");
        if (kid_n && kval_n && kval_n->content_len >= 32) {
            has_pk = 1;
            r_pkid = read_be_u(kid_n->content, kid_n->content_len);
            memcpy(r_pkpub, kval_n->content, 32);
        }
    }

    wa_signal_session_t sig;
    if (signal_init_outbound(&sig, &sess->ident_kp, r_reg, id_n->content,
                             r_sid, sval_n->content, has_pk, r_pkid, r_pkpub) == 0) {
        wa_send_encrypted_text(noise, ws, sess, g_wa_pending.jid, &sig, g_wa_pending.text);
    } else {
        wa_emit_log("signal_init_outbound failed");
    }
    g_wa_pending.active = 0;
}

static void handle_usync_result(const wa_node_t *node) {
    const wa_node_t *us = wa_node_find_child(node, "usync");
    const wa_node_t *lst = wa_node_find_child(us, "list");
    if (!lst) return;
    for (size_t i = 0; i < lst->child_count; ++i) {
        const wa_node_t *u = lst->children[i];
        const char *jid = wa_node_get_attr(u, "jid");
        if (!jid) continue;
        const wa_node_t *biz = wa_node_find_child(u, "business");
        const wa_node_t *vn = wa_node_find_child(biz, "verified_name");
        const char *name = wa_node_get_attr(vn, "name");
        const wa_node_t *lid_n = wa_node_find_child(u, "lid");
        const char *lid = wa_node_get_attr(lid_n, "val");
        if (name && name[0]) {
            store_update_contact_name(jid, name);
            if (lid) store_update_contact_name(lid, name);
        } else if (lid && strstr(jid, "@s.whatsapp.net")) {
            char pn[64];
            snprintf(pn, sizeof(pn), "%s", jid);
            char *at = strchr(pn, '@');
            if (at) *at = '\0';
            store_update_contact_name(lid, pn);
        }
    }
    wa_emit_refresh();
}

typedef struct {
    char host[128];
    char url_path[512];
    char jid[128];
} pp_dl_t;

static void *pp_download_worker(void *arg) {
    pp_dl_t *dl = arg;
    uint8_t *img = NULL;
    size_t ilen = 0;
    if (tls_http_get(dl->host, 443, dl->url_path, &img, &ilen) == 0 && ilen > 0) {
        char path[576], tmp[592];
        store_jid_path("pp_", dl->jid, ".jpg", path, sizeof(path));
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        FILE *f = fopen(tmp, "wb");
        if (f) {
            int ok = fwrite(img, 1, ilen, f) == ilen;
            fclose(f);
            if (ok) rename(tmp, path);
            else remove(tmp);
        }
        free(img);
        wa_emit_refresh();
    } else {
        free(img);
    }
    free(dl);
    return NULL;
}

static void handle_pp_result(const wa_node_t *node, const char *target_jid) {
    const wa_node_t *pic = wa_node_find_child(node, "picture");
    const char *url = wa_node_get_attr(pic, "url");
    if (!url || strncmp(url, "https://", 8) != 0 || !target_jid || !target_jid[0]) return;
    const char *host_start = url + 8;
    const char *slash = strchr(host_start, '/');
    if (!slash) return;
    size_t hlen = (size_t)(slash - host_start);
    if (hlen >= 128) return;

    pp_dl_t *dl = calloc(1, sizeof(*dl));
    if (!dl) return;
    memcpy(dl->host, host_start, hlen);
    snprintf(dl->url_path, sizeof(dl->url_path), "%s", slash);
    snprintf(dl->jid, sizeof(dl->jid), "%s", target_jid);
    pthread_t th;
    if (pthread_create(&th, NULL, pp_download_worker, dl) == 0) pthread_detach(th);
    else free(dl);
}

static void handle_incoming_message(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                                    const wa_session_t *sess) {
    const char *from = wa_node_get_attr(node, "from");
    const char *msg_id = wa_node_get_attr(node, "id");
    const char *part = wa_node_get_attr(node, "participant");
    const char *notify = wa_node_get_attr(node, "notify");
    const char *ts_str = wa_node_get_attr(node, "t");
    const char *sender = part ? part : from;
    if (!from || !msg_id || !sender) return;

    store_upsert_contact(from, notify);
    int64_t ts = ts_str ? atoll(ts_str) : 0;

    wa_node_t *rcpt = wa_node_new("receipt");
    wa_node_set_attr(rcpt, "to", from);
    wa_node_set_attr(rcpt, "id", msg_id);
    wa_node_set_attr(rcpt, "type", "delivery");
    if (part) wa_node_set_attr(rcpt, "participant", part);
    wa_send_node(noise, ws, rcpt);
    wa_node_free(rcpt);

    const wa_node_t *enc = wa_node_find_child(node, "enc");
    if (!enc || !enc->content || enc->content_len == 0) return;
    const char *etype = wa_node_get_attr(enc, "type");
    if (!etype) return;

    wa_signal_session_t sig = {0};
    uint8_t *pt = NULL;
    size_t pt_len = 0;
    int rc = -1;

    if (strcmp(etype, "pkmsg") == 0) {
        rc = signal_decrypt_pkmsg(&sig, &sess->ident_kp, &sess->skey_kp,
                                  g_prekeys.keys, WA_PREKEY_COUNT,
                                  enc->content, enc->content_len, &pt, &pt_len);
    } else if (strcmp(etype, "msg") == 0) {
        if (session_load_sig(sender, &sig) == 0) {
            rc = signal_decrypt_msg(&sig, &sess->ident_kp, enc->content, enc->content_len,
                                    &pt, &pt_len);
        }
    }

    if (rc == 0) {
        session_save_sig(sender, &sig);
        char text[512];
        if (signal_decode_text_msg(pt, pt_len, text, sizeof(text)) == 0) {
            char lbuf[640];
            snprintf(lbuf, sizeof(lbuf), "[IN] %s: %s", sender, text);
            printf("%s\n", lbuf);
            wa_emit_log(lbuf);
            store_add_message(from, 0, ts, text);
            wa_emit_refresh();
        } else {
            wa_history_notif_t hn;
            if (signal_extract_history_notif(pt, pt_len, &hn) == 0) {
                wa_process_history_sync(&hn);
            } else if (wa_handle_appstate_msg(pt, pt_len) == 0) {
                wa_request_appstate_sync(noise, ws);
            } else {
                char lbuf[160];
                snprintf(lbuf, sizeof(lbuf), "[IN] %s (non-text %zu bytes)", sender, pt_len);
                printf("%s\n", lbuf);
                wa_emit_log(lbuf);
            }
        }
        free(pt);
    } else {
        char lbuf[160];
        snprintf(lbuf, sizeof(lbuf), "[IN] %s (decrypt %s skipped)", sender, etype);
        printf("%s\n", lbuf);
        wa_emit_log(lbuf);
    }
}

static void handle_pair_device(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                               const wa_node_t *pd, const wa_session_t *sess) {
    const wa_node_t *ref = wa_node_find_child(pd, "ref");
    if (ref && ref->content && ref->content_len > 0) {
        char ref_str[256];
        size_t rlen = ref->content_len < sizeof(ref_str) - 1 ? ref->content_len : sizeof(ref_str) - 1;
        memcpy(ref_str, ref->content, rlen);
        ref_str[rlen] = '\0';

        char n_b64[64], i_b64[64], a_b64[64], qr_full[512];
        b64_encode(sess->noise_kp.pub, 32, n_b64, sizeof(n_b64));
        b64_encode(sess->ident_kp.pub, 32, i_b64, sizeof(i_b64));
        b64_encode(sess->adv_secret, 32, a_b64, sizeof(a_b64));
        snprintf(qr_full, sizeof(qr_full), "%s,%s,%s,%s", ref_str, n_b64, i_b64, a_b64);

        printf("\n[QR PAYLOAD]\n%s\n\n", qr_full);
        fflush(stdout);
        wa_emit_state("PAIRING", NULL);
        wa_emit_qr(qr_full);
    }
    const char *iq_id = wa_node_get_attr(node, "id");
    if (iq_id) {
        wa_node_t *ack = wa_node_new("iq");
        wa_node_set_attr(ack, "to", "s.whatsapp.net");
        wa_node_set_attr(ack, "type", "result");
        wa_node_set_attr(ack, "id", iq_id);
        wa_send_node(noise, ws, ack);
        wa_node_free(ack);
    }
}

int wa_handle_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                   wa_session_t *sess) {
    wa_node_dump(node, 0);

    if (strcmp(node->tag, "failure") == 0) {
        const char *reason = wa_node_get_attr(node, "reason");
        if (reason && (strcmp(reason, "401") == 0 || strcmp(reason, "403") == 0 || strcmp(reason, "405") == 0)) {
            session_clear();
            wa_emit_state("DISCONNECTED", "logged out, re-pairing");
        } else {
            wa_emit_state("DISCONNECTED", "login failed, retrying");
        }
        return 1;
    }

    if (strcmp(node->tag, "stream:error") == 0) {
        const char *code = wa_node_get_attr(node, "code");
        const wa_node_t *conf = wa_node_find_child(node, "conflict");
        const char *ctype = wa_node_get_attr(conf, "type");
        if ((code && strcmp(code, "401") == 0) ||
            (ctype && strcmp(ctype, "device_removed") == 0)) {
            session_clear();
            wa_emit_state("DISCONNECTED", "device removed, re-pairing");
            return 1;
        }
        wa_emit_log("stream:error -> reconnecting with session.bin");
        return 1;
    }

    if (strcmp(node->tag, "success") == 0) {
        char jid_buf[64];
        snprintf(jid_buf, sizeof(jid_buf), "%llu:%u@s.whatsapp.net",
                 (unsigned long long)sess->username, sess->device);
        wa_emit_state("CONNECTED", jid_buf);
        session_load_or_init_prekeys();
        if (!g_prekeys.uploaded) wa_upload_prekeys(noise, ws, sess);
        wa_node_t *iq = wa_node_new("iq");
        wa_node_set_attr(iq, "to", "s.whatsapp.net");
        wa_node_set_attr(iq, "type", "set");
        wa_node_set_attr(iq, "xmlns", "passive");
        wa_node_set_attr(iq, "id", "active_1");
        wa_node_add_child(iq, wa_node_new("active"));
        wa_send_node(noise, ws, iq);
        wa_node_free(iq);
        wa_emit_log("logged in!");
        wa_request_appstate_sync(noise, ws);
        return 0;
    }

    const wa_node_t *pd = wa_node_find_child(node, "pair-device");
    if (pd) { handle_pair_device(noise, ws, node, pd, sess); return 0; }
    if (wa_node_find_child(node, "pair-success")) { handle_pair_success(noise, ws, node, sess); return 0; }
    if (strcmp(node->tag, "message") == 0) { handle_incoming_message(noise, ws, node, sess); return 0; }

    if (strcmp(node->tag, "notification") == 0 || strcmp(node->tag, "receipt") == 0) {
        const char *id = wa_node_get_attr(node, "id");
        const char *from = wa_node_get_attr(node, "from");
        const char *stype = wa_node_get_attr(node, "type");
        const char *part = wa_node_get_attr(node, "participant");
        if (id && from) {
            wa_node_t *ack = wa_node_new("ack");
            wa_node_set_attr(ack, "id", id);
            wa_node_set_attr(ack, "to", from);
            wa_node_set_attr(ack, "class", node->tag);
            if (stype) wa_node_set_attr(ack, "type", stype);
            if (part) wa_node_set_attr(ack, "participant", part);
            wa_send_node(noise, ws, ack);
            wa_node_free(ack);
        }
        if (strcmp(node->tag, "notification") == 0 && stype && strcmp(stype, "server_sync") == 0) {
            for (size_t i = 0; i < node->child_count; ++i) {
                const char *cname = wa_node_get_attr(node->children[i], "name");
                if (cname && strcmp(cname, "critical_unblock_low") == 0) {
                    wa_request_appstate_sync(noise, ws);
                    break;
                }
            }
        }
        return 0;
    }

    const char *xmlns = wa_node_get_attr(node, "xmlns");
    const char *type = wa_node_get_attr(node, "type");
    const char *iq_id = wa_node_get_attr(node, "id");
    if (strcmp(node->tag, "iq") == 0 && type && strcmp(type, "result") == 0 && iq_id) {
        if (strcmp(iq_id, "getkey_1") == 0) handle_getkey_result(noise, ws, node, sess);
        else if (strcmp(iq_id, "usync_1") == 0) handle_usync_result(node);
        else if (strncmp(iq_id, "pp_", 3) == 0) handle_pp_result(node, iq_id + 3);
        else if (strcmp(iq_id, "appstate_1") == 0) wa_handle_appstate_iq(node);
        return 0;
    }
    if (strcmp(node->tag, "iq") == 0 && xmlns && strcmp(xmlns, "urn:xmpp:ping") == 0 &&
        type && strcmp(type, "get") == 0 && iq_id) {
        wa_node_t *pong = wa_node_new("iq");
        wa_node_set_attr(pong, "to", "s.whatsapp.net");
        wa_node_set_attr(pong, "type", "result");
        wa_node_set_attr(pong, "id", iq_id);
        wa_send_node(noise, ws, pong);
        wa_node_free(pong);
    }
    return 0;
}
