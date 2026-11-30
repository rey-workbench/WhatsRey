#include "noise.h"
#include "pb.h"
#include "signal_wa.h"
#include "store.h"
#include "ui_gtk.h"
#include "wabinary.h"
#include "ws_tls.h"

#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <unistd.h>

#define SESSION_FILE "session.bin"
#define PREKEY_FILE  "prekeys.bin"
#define ADV_ACC_FILE "adv_account.bin"
#define SESSION_MAGIC 0x53424157U /* "WABS" */
#define PREKEY_COUNT  16

typedef struct {
    uint32_t magic;
    uint32_t version;
    noise_keypair_t noise_kp;
    noise_keypair_t ident_kp;
    noise_keypair_t skey_kp;
    uint8_t adv_secret[32];
    uint32_t reg_id;
    uint32_t skey_id;
    uint64_t username;
    uint32_t device;
} wa_session_t;

typedef struct {
    int uploaded;
    wa_prekey_t keys[PREKEY_COUNT];
} wa_prekey_store_t;

static pthread_mutex_t g_q_mu = PTHREAD_MUTEX_INITIALIZER;
static wa_prekey_store_t g_prekeys = {0};

static struct {
    int queued;
    char jid[128];
    char text[1024];
} g_outbox = {0};

static struct {
    int queued;
    char jid[128];
} g_lookup_box = {0};

static struct {
    int active;
    char jid[160];
    char text[1024];
} g_pending = {0};

static void b64_encode(const uint8_t *in, size_t len, char *out, size_t out_cap) {
    if (out_cap < ((len + 2) / 3) * 4 + 1) {
        if (out_cap > 0) out[0] = '\0';
        return;
    }
    int n = EVP_EncodeBlock((unsigned char *)out, in, (int)len);
    if (n >= 0 && (size_t)n < out_cap) out[n] = '\0';
}

static uint32_t rand_u32(void) {
    uint32_t v = 0;
    RAND_bytes((unsigned char *)&v, sizeof(v));
    return v;
}

static void write_be32(uint8_t out[4], uint32_t v) {
    out[0] = (uint8_t)((v >> 24) & 0xFF);
    out[1] = (uint8_t)((v >> 16) & 0xFF);
    out[2] = (uint8_t)((v >> 8) & 0xFF);
    out[3] = (uint8_t)(v & 0xFF);
}

static void write_be24(uint8_t out[3], uint32_t v) {
    out[0] = (uint8_t)((v >> 16) & 0xFF);
    out[1] = (uint8_t)((v >> 8) & 0xFF);
    out[2] = (uint8_t)(v & 0xFF);
}

static uint32_t read_be_u(const uint8_t *p, size_t len) {
    uint32_t v = 0;
    for (size_t i = 0; i < len && i < 4; ++i) v = (v << 8) | p[i];
    return v;
}

static int load_session(wa_session_t *s) {
    FILE *f = fopen(SESSION_FILE, "rb");
    if (!f) return -1;
    size_t n = fread(s, 1, sizeof(*s), f);
    fclose(f);
    if (n != sizeof(*s) || s->magic != SESSION_MAGIC || s->version != 1) return -1;
    return 0;
}

static int save_session(const wa_session_t *s) {
    FILE *f = fopen(SESSION_FILE, "wb");
    if (!f) return -1;
    size_t n = fwrite(s, 1, sizeof(*s), f);
    fclose(f);
    return n == sizeof(*s) ? 0 : -1;
}

static void load_or_init_prekeys(void) {
    FILE *f = fopen(PREKEY_FILE, "rb");
    if (f) {
        size_t n = fread(&g_prekeys, 1, sizeof(g_prekeys), f);
        fclose(f);
        if (n == sizeof(g_prekeys)) return;
    }
    memset(&g_prekeys, 0, sizeof(g_prekeys));
    for (size_t i = 0; i < PREKEY_COUNT; ++i) {
        g_prekeys.keys[i].id = (uint32_t)(i + 1);
        noise_x25519_keygen(&g_prekeys.keys[i].kp);
    }
    f = fopen(PREKEY_FILE, "wb");
    if (f) { fwrite(&g_prekeys, 1, sizeof(g_prekeys), f); fclose(f); }
}

static void save_prekeys(void) {
    FILE *f = fopen(PREKEY_FILE, "wb");
    if (f) { fwrite(&g_prekeys, 1, sizeof(g_prekeys), f); fclose(f); }
}

static void sig_path_for(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "sig_");
    size_t pos = 4;
    for (size_t i = 0; jid[i] && pos + 5 < cap; ++i) {
        char c = jid[i];
        out[pos++] = (c == '@' || c == ':' || c == '/' || c == '\\') ? '_' : c;
    }
    snprintf(out + pos, cap - pos, ".bin");
}

static int load_sig_sess(const char *jid, wa_signal_session_t *s) {
    char path[160];
    sig_path_for(jid, path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(s, 1, sizeof(*s), f);
    fclose(f);
    return n == sizeof(*s) ? 0 : -1;
}

static void save_sig_sess(const char *jid, const wa_signal_session_t *s) {
    char path[160];
    sig_path_for(jid, path, sizeof(path));
    FILE *f = fopen(path, "wb");
    if (f) { fwrite(s, 1, sizeof(*s), f); fclose(f); }
}

static void send_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node) {
    uint8_t *enc = NULL;
    size_t elen = 0;
    if (wa_node_encode(node, &enc, &elen) == 0) {
        noise_send(noise, ws, enc, elen);
        free(enc);
    }
}

static wa_node_t *make_bin_node(const char *tag, const uint8_t *data, size_t len) {
    wa_node_t *n = wa_node_new(tag);
    if (!n) return NULL;
    n->content = malloc(len ? len : 1);
    if (!n->content) { wa_node_free(n); return NULL; }
    if (len > 0) memcpy(n->content, data, len);
    n->content_len = len;
    return n;
}

static void upload_prekeys(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess) {
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net");
    wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "encrypt");
    wa_node_set_attr(iq, "id", "upload_pk_1");

    uint8_t reg_be[4], kt = 0x05;
    write_be32(reg_be, sess->reg_id);
    wa_node_add_child(iq, make_bin_node("registration", reg_be, 4));
    wa_node_add_child(iq, make_bin_node("type", &kt, 1));
    wa_node_add_child(iq, make_bin_node("identity", sess->ident_kp.pub, 32));

    wa_node_t *list = wa_node_new("list");
    for (size_t i = 0; i < PREKEY_COUNT; ++i) {
        wa_node_t *k = wa_node_new("key");
        uint8_t id_be[3];
        write_be24(id_be, g_prekeys.keys[i].id);
        wa_node_add_child(k, make_bin_node("id", id_be, 3));
        wa_node_add_child(k, make_bin_node("value", g_prekeys.keys[i].kp.pub, 32));
        wa_node_add_child(list, k);
    }
    wa_node_add_child(iq, list);

    uint8_t skey_msg[33], skey_sig[64], sid_be[3];
    skey_msg[0] = 0x05;
    memcpy(skey_msg + 1, sess->skey_kp.pub, 32);
    noise_xeddsa_sign(sess->ident_kp.priv, skey_msg, sizeof(skey_msg), skey_sig);
    write_be24(sid_be, sess->skey_id);

    wa_node_t *skey = wa_node_new("skey");
    wa_node_add_child(skey, make_bin_node("id", sid_be, 3));
    wa_node_add_child(skey, make_bin_node("value", sess->skey_kp.pub, 32));
    wa_node_add_child(skey, make_bin_node("signature", skey_sig, 64));
    wa_node_add_child(iq, skey);

    send_node(noise, ws, iq);
    wa_node_free(iq);
    g_prekeys.uploaded = 1;
    save_prekeys();
    ui_gtk_log("uploaded 16 prekeys");
}

static void send_encrypted_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                                const char *to_jid, wa_signal_session_t *sig, const char *text) {
    uint8_t *pt = NULL;
    size_t pt_len = 0;
    if (signal_encode_text_msg(text, &pt, &pt_len) != 0) return;

    uint8_t *ct = NULL;
    size_t ct_len = 0;
    int is_pkmsg = 0;
    int rc = signal_encrypt(sig, &sess->ident_kp, sess->reg_id, pt, pt_len, &ct, &ct_len, &is_pkmsg);
    free(pt);
    if (rc != 0) return;
    save_sig_sess(to_jid, sig);

    char msg_id[32];
    snprintf(msg_id, sizeof(msg_id), "3EB0%08X", rand_u32());

    wa_node_t *msg = wa_node_new("message");
    wa_node_set_attr(msg, "id", msg_id);
    wa_node_set_attr(msg, "to", to_jid);
    wa_node_set_attr(msg, "type", "text");

    wa_node_t *parts = wa_node_new("participants");
    wa_node_t *to_n = wa_node_new("to");
    wa_node_set_attr(to_n, "jid", to_jid);
    wa_node_t *enc = make_bin_node("enc", ct, ct_len);
    free(ct);
    wa_node_set_attr(enc, "v", "2");
    wa_node_set_attr(enc, "type", is_pkmsg ? "pkmsg" : "msg");
    wa_node_add_child(to_n, enc);
    wa_node_add_child(parts, to_n);
    wa_node_add_child(msg, parts);

    if (is_pkmsg) {
        FILE *af = fopen(ADV_ACC_FILE, "rb");
        if (af) {
            uint8_t abuf[1024];
            size_t alen = fread(abuf, 1, sizeof(abuf), af);
            fclose(af);
            if (alen > 0) wa_node_add_child(msg, make_bin_node("device-identity", abuf, alen));
        }
    }

    send_node(noise, ws, msg);
    wa_node_free(msg);

    char lbuf[256];
    snprintf(lbuf, sizeof(lbuf), "[OUT] %s: %s", to_jid, text);
    printf("%s\n", lbuf);
    ui_gtk_log(lbuf);
    store_add_message(to_jid, 1, 0, text);
    ui_gtk_refresh_chats();
}

static void on_ui_send(const char *jid, const char *text) {
    pthread_mutex_lock(&g_q_mu);
    snprintf(g_outbox.jid, sizeof(g_outbox.jid), "%s", jid);
    snprintf(g_outbox.text, sizeof(g_outbox.text), "%s", text);
    g_outbox.queued = 1;
    pthread_mutex_unlock(&g_q_mu);
}

static void on_ui_lookup(const char *jid) {
    pthread_mutex_lock(&g_q_mu);
    snprintf(g_lookup_box.jid, sizeof(g_lookup_box.jid), "%s", jid);
    g_lookup_box.queued = 1;
    pthread_mutex_unlock(&g_q_mu);
}

static void process_outbox(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess) {
    char l_jid[128] = {0};
    pthread_mutex_lock(&g_q_mu);
    if (g_lookup_box.queued) {
        snprintf(l_jid, sizeof(l_jid), "%s", g_lookup_box.jid);
        g_lookup_box.queued = 0;
    }
    pthread_mutex_unlock(&g_q_mu);

    if (l_jid[0]) {
        wa_node_t *iq = wa_node_new("iq");
        wa_node_set_attr(iq, "to", "s.whatsapp.net");
        wa_node_set_attr(iq, "type", "get");
        wa_node_set_attr(iq, "xmlns", "usync");
        wa_node_set_attr(iq, "id", "usync_1");

        wa_node_t *us = wa_node_new("usync");
        wa_node_set_attr(us, "sid", "1");
        wa_node_set_attr(us, "mode", "query");
        wa_node_set_attr(us, "last", "true");
        wa_node_set_attr(us, "index", "0");
        wa_node_set_attr(us, "context", "interactive");

        wa_node_t *q = wa_node_new("query");
        wa_node_add_child(q, wa_node_new("contact"));
        wa_node_add_child(q, wa_node_new("status"));
        wa_node_add_child(q, wa_node_new("business"));
        wa_node_add_child(us, q);

        wa_node_t *lst = wa_node_new("list");
        wa_node_t *u = wa_node_new("user");
        wa_node_set_attr(u, "jid", l_jid);
        wa_node_t *ct = wa_node_new("contact");
        wa_node_set_attr(ct, "type", "in");
        wa_node_add_child(u, ct);
        wa_node_add_child(lst, u);
        wa_node_add_child(us, lst);
        wa_node_add_child(iq, us);

        send_node(noise, ws, iq);
        wa_node_free(iq);
    }
    char raw_jid[128], jid[160], text[1024];
    pthread_mutex_lock(&g_q_mu);
    if (!g_outbox.queued) {
        pthread_mutex_unlock(&g_q_mu);
        return;
    }
    snprintf(raw_jid, sizeof(raw_jid), "%s", g_outbox.jid);
    snprintf(text, sizeof(text), "%s", g_outbox.text);
    g_outbox.queued = 0;
    pthread_mutex_unlock(&g_q_mu);

    if (strchr(raw_jid, '@')) snprintf(jid, sizeof(jid), "%s", raw_jid);
    else snprintf(jid, sizeof(jid), "%s@s.whatsapp.net", raw_jid);

    wa_signal_session_t sig;
    if (load_sig_sess(jid, &sig) == 0) {
        send_encrypted_text(noise, ws, sess, jid, &sig, text);
        return;
    }

    snprintf(g_pending.jid, sizeof(g_pending.jid), "%s", jid);
    snprintf(g_pending.text, sizeof(g_pending.text), "%s", text);
    g_pending.active = 1;

    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net");
    wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "encrypt");
    wa_node_set_attr(iq, "id", "getkey_1");
    wa_node_t *key = wa_node_new("key");
    wa_node_t *usr = wa_node_new("user");
    wa_node_set_attr(usr, "jid", jid);
    wa_node_add_child(key, usr);
    wa_node_add_child(iq, key);
    send_node(noise, ws, iq);
    wa_node_free(iq);
    ui_gtk_log("fetching recipient prekey bundle...");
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
    FILE *af = fopen(ADV_ACC_FILE, "wb");
    if (af) { fwrite(full_acc.data, 1, full_acc.len, af); fclose(af); }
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
    send_node(noise, ws, iq);
    wa_node_free(iq);

    parse_jid_user_device(jid, &sess->username, &sess->device);
    if (save_session(sess) == 0) {
        printf("\n[PAIR SUCCESS] jid=%s (saved to %s)\n\n", jid, SESSION_FILE);
        ui_gtk_set_state("CONNECTED", jid);
        ui_gtk_set_qr("");
        ui_gtk_log("pair-success: session saved");
    }
}

static void handle_getkey_result(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                                 const wa_session_t *sess) {
    if (!g_pending.active) return;
    const wa_node_t *list = wa_node_find_child(node, "list");
    const wa_node_t *usr = wa_node_find_child(list, "user");
    if (!usr) { g_pending.active = 0; return; }

    const wa_node_t *reg_n = wa_node_find_child(usr, "registration");
    const wa_node_t *id_n = wa_node_find_child(usr, "identity");
    const wa_node_t *skey_n = wa_node_find_child(usr, "skey");
    const wa_node_t *key_n = wa_node_find_child(usr, "key");
    const wa_node_t *sid_n = wa_node_find_child(skey_n, "id");
    const wa_node_t *sval_n = wa_node_find_child(skey_n, "value");
    if (!reg_n || !id_n || id_n->content_len < 32 || !sid_n || !sval_n || sval_n->content_len < 32) {
        g_pending.active = 0;
        ui_gtk_log("incomplete prekey bundle");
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
        send_encrypted_text(noise, ws, sess, g_pending.jid, &sig, g_pending.text);
    } else {
        ui_gtk_log("signal_init_outbound failed");
    }
    g_pending.active = 0;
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
        store_upsert_contact(jid, name);
    }
    ui_gtk_refresh_chats();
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
    send_node(noise, ws, rcpt);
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
                                  g_prekeys.keys, PREKEY_COUNT,
                                  enc->content, enc->content_len, &pt, &pt_len);
    } else if (strcmp(etype, "msg") == 0) {
        if (load_sig_sess(sender, &sig) == 0) {
            rc = signal_decrypt_msg(&sig, &sess->ident_kp, enc->content, enc->content_len,
                                    &pt, &pt_len);
        }
    }

    if (rc == 0) {
        save_sig_sess(sender, &sig);
        char text[512];
        if (signal_decode_text_msg(pt, pt_len, text, sizeof(text)) == 0) {
            char lbuf[640];
            snprintf(lbuf, sizeof(lbuf), "[IN] %s: %s", sender, text);
            printf("%s\n", lbuf);
            ui_gtk_log(lbuf);
            store_add_message(from, 0, ts, text);
            ui_gtk_refresh_chats();
        }
        free(pt);
    } else {
        char lbuf[160];
        snprintf(lbuf, sizeof(lbuf), "[IN] %s (decrypt %s skipped)", sender, etype);
        ui_gtk_log(lbuf);
    }
}

static int handle_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node,
                       wa_session_t *sess) {
    wa_node_dump(node, 0);

    if (strcmp(node->tag, "stream:error") == 0) {
        const char *code = wa_node_get_attr(node, "code");
        if (code && strcmp(code, "515") == 0) {
            ui_gtk_log("stream:error 515 -> reconnecting with session.bin");
            return 1;
        }
    }

    if (strcmp(node->tag, "success") == 0) {
        load_or_init_prekeys();
        if (!g_prekeys.uploaded) upload_prekeys(noise, ws, sess);
        ui_gtk_log("logged in!");
        return 0;
    }

    const wa_node_t *pd = wa_node_find_child(node, "pair-device");
    if (pd) {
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
            ui_gtk_set_state("PAIRING", NULL);
            ui_gtk_set_qr(qr_full);
        }
        const char *iq_id = wa_node_get_attr(node, "id");
        if (iq_id) {
            wa_node_t *ack = wa_node_new("iq");
            wa_node_set_attr(ack, "to", "s.whatsapp.net");
            wa_node_set_attr(ack, "type", "result");
            wa_node_set_attr(ack, "id", iq_id);
            send_node(noise, ws, ack);
            wa_node_free(ack);
        }
        return 0;
    }

    if (wa_node_find_child(node, "pair-success")) {
        handle_pair_success(noise, ws, node, sess);
        return 0;
    }

    if (strcmp(node->tag, "message") == 0) {
        handle_incoming_message(noise, ws, node, sess);
        return 0;
    }

    const char *xmlns = wa_node_get_attr(node, "xmlns");
    const char *type = wa_node_get_attr(node, "type");
    const char *iq_id = wa_node_get_attr(node, "id");
    if (strcmp(node->tag, "iq") == 0 && type && strcmp(type, "result") == 0 &&
        iq_id && strcmp(iq_id, "getkey_1") == 0) {
        handle_getkey_result(noise, ws, node, sess);
        return 0;
    }
    if (strcmp(node->tag, "iq") == 0 && type && strcmp(type, "result") == 0 &&
        iq_id && strcmp(iq_id, "usync_1") == 0) {
        handle_usync_result(node);
        return 0;
    }
    if (strcmp(node->tag, "iq") == 0 && xmlns && strcmp(xmlns, "urn:xmpp:ping") == 0 &&
        type && strcmp(type, "get") == 0 && iq_id) {
        wa_node_t *pong = wa_node_new("iq");
        wa_node_set_attr(pong, "to", "s.whatsapp.net");
        wa_node_set_attr(pong, "type", "result");
        wa_node_set_attr(pong, "id", iq_id);
        send_node(noise, ws, pong);
        wa_node_free(pong);
    }
    return 0;
}

typedef struct {
    const char *host;
    uint16_t port;
    const char *path;
} wa_args_t;

static void *wa_worker(void *arg) {
    wa_args_t *wa = arg;
    for (;;) {
        int need_reconnect = 0;
        ui_gtk_set_state("CONNECTING", "");

        wa_session_t sess = {0};
        int has_session = (load_session(&sess) == 0 && sess.username != 0);
        if (!has_session) {
            sess.magic = SESSION_MAGIC;
            sess.version = 1;
            if (noise_x25519_keygen(&sess.noise_kp) != 0 ||
                noise_x25519_keygen(&sess.ident_kp) != 0 ||
                noise_x25519_keygen(&sess.skey_kp) != 0 ||
                RAND_bytes(sess.adv_secret, sizeof(sess.adv_secret)) != 1) {
                ui_gtk_set_state("ERROR", "keygen failed");
                return NULL;
            }
            sess.reg_id = (rand_u32() % 16380) + 1;
            sess.skey_id = (rand_u32() & 0xFFFFFF) | 1;
        } else {
            printf("loaded %s (username=%llu, device=%u)\n", SESSION_FILE,
                   (unsigned long long)sess.username, sess.device);
        }

        pb_buf_t payload;
        pb_buf_init(&payload);
        if (has_session) {
            if (pb_encode_client_payload_login(sess.username, sess.device, &payload) != 0) {
                pb_buf_free(&payload);
                return NULL;
            }
        } else {
            wa_reg_data_t reg = {0};
            reg.reg_id = sess.reg_id;
            memcpy(reg.identity_pub, sess.ident_kp.pub, 32);
            reg.skey_id = sess.skey_id;
            memcpy(reg.skey_pub, sess.skey_kp.pub, 32);
            uint8_t skey_msg[33];
            skey_msg[0] = 0x05;
            memcpy(skey_msg + 1, sess.skey_kp.pub, 32);
            if (noise_xeddsa_sign(sess.ident_kp.priv, skey_msg, sizeof(skey_msg), reg.skey_sig) != 0 ||
                pb_encode_client_payload_reg(&reg, &payload) != 0) {
                pb_buf_free(&payload);
                return NULL;
            }
        }

        ws_tls_t ws;
        if (ws_tls_connect(&ws, wa->host, wa->port, wa->path) != 0) {
            pb_buf_free(&payload);
            ui_gtk_set_state("DISCONNECTED", "ws_tls_connect failed");
            return NULL;
        }

        noise_ctx_t noise;
        if (noise_handshake(&noise, &ws, &sess.noise_kp, payload.data, payload.len) != 0) {
            pb_buf_free(&payload);
            ws_tls_close(&ws);
            ui_gtk_set_state("DISCONNECTED", "noise_handshake failed");
            return NULL;
        }
        pb_buf_free(&payload);

        if (has_session) {
            char jid_buf[64];
            snprintf(jid_buf, sizeof(jid_buf), "%llu:%u@s.whatsapp.net",
                     (unsigned long long)sess.username, sess.device);
            ui_gtk_set_state("CONNECTED", jid_buf);
        }

        for (;;) {
            process_outbox(&noise, &ws, &sess);

            if (ws.rx_pos >= ws.rx_len && SSL_pending(ws.ssl) == 0) {
                fd_set rfds;
                FD_ZERO(&rfds);
                FD_SET(ws.sock, &rfds);
                struct timeval tv = {.tv_sec = 0, .tv_usec = 100000};
                int sel = select(ws.sock + 1, &rfds, NULL, NULL, &tv);
                if (sel == 0) continue;
                if (sel < 0) break;
            }

            uint8_t *pt = NULL;
            size_t pt_len = 0;
            if (noise_recv(&noise, &ws, &pt, &pt_len) != 0) {
                ui_gtk_set_state("DISCONNECTED", "stream closed");
                break;
            }
            wa_node_t *node = NULL;
            if (wa_node_decode(pt, pt_len, &node) == 0) {
                int act = handle_node(&noise, &ws, node, &sess);
                wa_node_free(node);
                if (act == 1) {
                    need_reconnect = 1;
                    free(pt);
                    break;
                }
            }
            free(pt);
        }

        ws_tls_close(&ws);
        if (!need_reconnect) break;
        sleep(1);
    }
    return NULL;
}

int main(int argc, char **argv) {
    wa_args_t wa = {.host = "web.whatsapp.com", .port = 443, .path = "/ws/chat"};
    int cli_mode = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [--cli] [host] [port]\n", argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--cli") == 0) {
            cli_mode = 1;
        } else if (strcmp(wa.host, "web.whatsapp.com") == 0 && i == 1) {
            wa.host = argv[i];
        } else if (atoi(argv[i]) > 0) {
            wa.port = (uint16_t)atoi(argv[i]);
        }
    }

    store_init();
    ui_gtk_set_send_cb(on_ui_send);
    ui_gtk_set_lookup_cb(on_ui_lookup);
    if (cli_mode) {
        wa_worker(&wa);
        return 0;
    }
    return ui_gtk_run(1, argv, wa_worker, &wa);
}
