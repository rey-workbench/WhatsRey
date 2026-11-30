#include "wa.h"

#include "proto/pb.h"
#include "store/store.h"

#include <openssl/rand.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t g_q_mu = PTHREAD_MUTEX_INITIALIZER;

#define OUTBOX_CAP 32

typedef struct {
    char jid[128];
    char text[1024];
} outbox_item_t;

static struct {
    outbox_item_t items[OUTBOX_CAP];
    size_t head;
    size_t count;
} g_outbox = {0};

static struct {
    int queued;
    char jid[128];
} g_lookup_box = {0};

static struct {
    int queued;
    char jid[128];
} g_pp_box = {0};

wa_pending_t g_wa_pending = {0};

static wa_events_t g_events = {0};

void wa_set_events(const wa_events_t *ev) {
    if (ev) g_events = *ev;
}

void wa_emit_state(const char *state, const char *detail) {
    if (g_events.on_state) g_events.on_state(state, detail);
}

void wa_emit_qr(const char *qr_payload) {
    if (g_events.on_qr) g_events.on_qr(qr_payload);
}

void wa_emit_log(const char *line) {
    if (g_events.on_log) g_events.on_log(line);
}

void wa_emit_refresh(void) {
    if (g_events.on_refresh) g_events.on_refresh();
}

uint32_t wa_rand_u32(void) {
    uint32_t v = 0;
    RAND_bytes((unsigned char *)&v, sizeof(v));
    return v;
}

void wa_send_node(noise_ctx_t *noise, ws_tls_t *ws, const wa_node_t *node) {
    uint8_t *enc = NULL;
    size_t elen = 0;
    if (wa_node_encode(node, &enc, &elen) == 0) {
        noise_send(noise, ws, enc, elen);
        free(enc);
    }
}

wa_node_t *wa_make_bin_node(const char *tag, const uint8_t *data, size_t len) {
    wa_node_t *n = wa_node_new(tag);
    if (!n) return NULL;
    n->content = malloc(len ? len : 1);
    if (!n->content) { wa_node_free(n); return NULL; }
    if (len > 0) memcpy(n->content, data, len);
    n->content_len = len;
    return n;
}

void wa_upload_prekeys(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess) {
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net");
    wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "encrypt");
    wa_node_set_attr(iq, "id", "upload_pk_1");

    uint8_t reg_be[4], kt = 0x05;
    pb_write_be32(reg_be, sess->reg_id);
    wa_node_add_child(iq, wa_make_bin_node("registration", reg_be, 4));
    wa_node_add_child(iq, wa_make_bin_node("type", &kt, 1));
    wa_node_add_child(iq, wa_make_bin_node("identity", sess->ident_kp.pub, 32));

    wa_node_t *list = wa_node_new("list");
    for (size_t i = 0; i < WA_PREKEY_COUNT; ++i) {
        wa_node_t *k = wa_node_new("key");
        uint8_t id_be[3];
        pb_write_be24(id_be, g_prekeys.keys[i].id);
        wa_node_add_child(k, wa_make_bin_node("id", id_be, 3));
        wa_node_add_child(k, wa_make_bin_node("value", g_prekeys.keys[i].kp.pub, 32));
        wa_node_add_child(list, k);
    }
    wa_node_add_child(iq, list);

    uint8_t skey_msg[33], skey_sig[64], sid_be[3];
    skey_msg[0] = 0x05;
    memcpy(skey_msg + 1, sess->skey_kp.pub, 32);
    noise_xeddsa_sign(sess->ident_kp.priv, skey_msg, sizeof(skey_msg), skey_sig);

    wa_node_t *skey = wa_node_new("skey");
    pb_write_be24(sid_be, sess->skey_id);
    wa_node_add_child(skey, wa_make_bin_node("id", sid_be, 3));
    wa_node_add_child(skey, wa_make_bin_node("value", sess->skey_kp.pub, 32));
    wa_node_add_child(skey, wa_make_bin_node("signature", skey_sig, 64));
    wa_node_add_child(iq, skey);

    wa_send_node(noise, ws, iq);
    wa_node_free(iq);
    g_prekeys.uploaded = 1;
    session_save_prekeys();
    wa_emit_log("uploaded 16 prekeys");
}

void wa_send_encrypted_text(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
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
    session_save_sig(to_jid, sig);

    char msg_id[32];
    snprintf(msg_id, sizeof(msg_id), "3EB0%08X", wa_rand_u32());

    wa_node_t *msg = wa_node_new("message");
    wa_node_set_attr(msg, "id", msg_id);
    wa_node_set_attr(msg, "to", to_jid);
    wa_node_set_attr(msg, "type", "text");

    wa_node_t *parts = wa_node_new("participants");
    wa_node_t *to_n = wa_node_new("to");
    wa_node_set_attr(to_n, "jid", to_jid);
    wa_node_t *enc = wa_make_bin_node("enc", ct, ct_len);
    free(ct);
    wa_node_set_attr(enc, "v", "2");
    wa_node_set_attr(enc, "type", is_pkmsg ? "pkmsg" : "msg");
    wa_node_add_child(to_n, enc);
    wa_node_add_child(parts, to_n);
    wa_node_add_child(msg, parts);

    if (is_pkmsg) {
        uint8_t abuf[1024];
        size_t alen = session_load_adv_acc(abuf, sizeof(abuf));
        if (alen > 0) wa_node_add_child(msg, wa_make_bin_node("device-identity", abuf, alen));
    }

    wa_send_node(noise, ws, msg);
    wa_node_free(msg);

    char lbuf[256];
    snprintf(lbuf, sizeof(lbuf), "[OUT] %s: %s", to_jid, text);
    printf("%s\n", lbuf);
    wa_emit_log(lbuf);
    store_add_message(to_jid, 1, 0, text);
    wa_emit_refresh();
}

void wa_on_ui_send(const char *jid, const char *text) {
    pthread_mutex_lock(&g_q_mu);
    if (g_outbox.count < OUTBOX_CAP) {
        size_t tail = (g_outbox.head + g_outbox.count) % OUTBOX_CAP;
        snprintf(g_outbox.items[tail].jid, sizeof(g_outbox.items[tail].jid), "%s", jid);
        snprintf(g_outbox.items[tail].text, sizeof(g_outbox.items[tail].text), "%s", text);
        g_outbox.count++;
    }
    pthread_mutex_unlock(&g_q_mu);
}

void wa_on_ui_lookup(const char *jid) {
    pthread_mutex_lock(&g_q_mu);
    snprintf(g_lookup_box.jid, sizeof(g_lookup_box.jid), "%s", jid);
    g_lookup_box.queued = 1;
    pthread_mutex_unlock(&g_q_mu);
}

void wa_on_ui_pp(const char *jid) {
    pthread_mutex_lock(&g_q_mu);
    snprintf(g_pp_box.jid, sizeof(g_pp_box.jid), "%s", jid);
    g_pp_box.queued = 1;
    pthread_mutex_unlock(&g_q_mu);
}

void wa_send_ping(noise_ctx_t *noise, ws_tls_t *ws) {
    wa_node_t *iq = wa_node_new("iq");
    wa_node_set_attr(iq, "to", "s.whatsapp.net");
    wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "w:p");
    wa_node_set_attr(iq, "id", "ping_1");
    wa_node_add_child(iq, wa_node_new("ping"));
    wa_send_node(noise, ws, iq);
    wa_node_free(iq);
}

static void send_usync_lookup(noise_ctx_t *noise, ws_tls_t *ws, const char *jid) {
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
    wa_node_add_child(q, wa_node_new("lid"));
    wa_node_add_child(us, q);

    wa_node_t *lst = wa_node_new("list");
    wa_node_t *u = wa_node_new("user");
    wa_node_set_attr(u, "jid", jid);
    wa_node_t *ct = wa_node_new("contact");
    wa_node_set_attr(ct, "type", "in");
    wa_node_add_child(u, ct);
    wa_node_add_child(lst, u);
    wa_node_add_child(us, lst);
    wa_node_add_child(iq, us);

    wa_send_node(noise, ws, iq);
    wa_node_free(iq);
}

void wa_process_outbox(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess) {
    char l_jid[128] = {0}, pp_jid[128] = {0};
    pthread_mutex_lock(&g_q_mu);
    if (g_lookup_box.queued) {
        snprintf(l_jid, sizeof(l_jid), "%s", g_lookup_box.jid);
        g_lookup_box.queued = 0;
    }
    if (g_pp_box.queued) {
        snprintf(pp_jid, sizeof(pp_jid), "%s", g_pp_box.jid);
        g_pp_box.queued = 0;
    }
    pthread_mutex_unlock(&g_q_mu);
    if (l_jid[0]) send_usync_lookup(noise, ws, l_jid);
    if (pp_jid[0]) {
        char iq_id[140];
        snprintf(iq_id, sizeof(iq_id), "pp_%s", pp_jid);
        wa_node_t *iq = wa_node_new("iq");
        wa_node_set_attr(iq, "to", "s.whatsapp.net");
        wa_node_set_attr(iq, "type", "get");
        wa_node_set_attr(iq, "xmlns", "w:profile:picture");
        wa_node_set_attr(iq, "id", iq_id);
        wa_node_set_attr(iq, "target", pp_jid);
        wa_node_t *pic = wa_node_new("picture");
        wa_node_set_attr(pic, "type", "preview");
        wa_node_set_attr(pic, "query", "url");
        wa_node_add_child(iq, pic);
        wa_send_node(noise, ws, iq);
        wa_node_free(iq);
    }

    if (g_wa_pending.active) return;

    char raw_jid[128], jid[160], text[1024];
    pthread_mutex_lock(&g_q_mu);
    if (g_outbox.count == 0) {
        pthread_mutex_unlock(&g_q_mu);
        return;
    }
    snprintf(raw_jid, sizeof(raw_jid), "%s", g_outbox.items[g_outbox.head].jid);
    snprintf(text, sizeof(text), "%s", g_outbox.items[g_outbox.head].text);
    g_outbox.head = (g_outbox.head + 1) % OUTBOX_CAP;
    g_outbox.count--;
    pthread_mutex_unlock(&g_q_mu);

    if (strchr(raw_jid, '@')) snprintf(jid, sizeof(jid), "%s", raw_jid);
    else snprintf(jid, sizeof(jid), "%s@s.whatsapp.net", raw_jid);

    wa_signal_session_t sig;
    if (session_load_sig(jid, &sig) == 0) {
        wa_send_encrypted_text(noise, ws, sess, jid, &sig, text);
        return;
    }

    snprintf(g_wa_pending.jid, sizeof(g_wa_pending.jid), "%s", jid);
    snprintf(g_wa_pending.text, sizeof(g_wa_pending.text), "%s", text);
    g_wa_pending.active = 1;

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
    wa_send_node(noise, ws, iq);
    wa_node_free(iq);
    wa_emit_log("fetching recipient prekey bundle...");
}
