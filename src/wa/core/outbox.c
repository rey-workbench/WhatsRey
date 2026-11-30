#include "wa/internal.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define OUTBOX_CAP 32

typedef struct { int is_media, is_ptt; char jid[128], text[1024], filepath[512]; } outbox_item_t;
typedef struct { int queued; char jid[128]; } jid_slot_t;

static pthread_mutex_t g_q_mu = PTHREAD_MUTEX_INITIALIZER;
static struct { outbox_item_t items[OUTBOX_CAP]; size_t head, count; } g_outbox = {0};
static jid_slot_t g_lookup_box = {0}, g_pp_box = {0}, g_pres_box = {0};

static void queue_slot(jid_slot_t *s, const char *jid) {
    pthread_mutex_lock(&g_q_mu);
    snprintf(s->jid, sizeof(s->jid), "%s", jid); s->queued = 1;
    pthread_mutex_unlock(&g_q_mu);
}

static void enqueue_msg(const char *jid, const char *text, const char *filepath, int is_media, int is_ptt) {
    pthread_mutex_lock(&g_q_mu);
    if (g_outbox.count < OUTBOX_CAP) {
        outbox_item_t *it = &g_outbox.items[(g_outbox.head + g_outbox.count) % OUTBOX_CAP];
        memset(it, 0, sizeof(*it));
        it->is_media = is_media; it->is_ptt = is_ptt;
        snprintf(it->jid, sizeof(it->jid), "%s", jid);
        if (text) snprintf(it->text, sizeof(it->text), "%s", text);
        if (filepath) snprintf(it->filepath, sizeof(it->filepath), "%s", filepath);
        g_outbox.count++;
    }
    pthread_mutex_unlock(&g_q_mu);
}

void wa_on_ui_send(const char *jid, const char *text) { enqueue_msg(jid, text, NULL, 0, 0); }
void wa_on_ui_send_media(const char *jid, const char *filepath, int is_ptt, const char *cap) { enqueue_msg(jid, cap, filepath, 1, is_ptt); }
void wa_on_ui_lookup(const char *jid) { queue_slot(&g_lookup_box, jid); }
void wa_on_ui_pp(const char *jid) { queue_slot(&g_pp_box, jid); }
void wa_on_ui_presence(const char *jid) { queue_slot(&g_pres_box, jid); }

static void send_usync(noise_ctx_t *noise, ws_tls_t *ws, const char *jid) {
    wa_node_t *iq = wa_node_new("iq"), *us = wa_node_new("usync"), *q = wa_node_new("query");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "usync"); wa_node_set_attr(iq, "id", "usync_1");
    wa_node_set_attr(us, "sid", "1"); wa_node_set_attr(us, "mode", "query");
    wa_node_set_attr(us, "last", "true"); wa_node_set_attr(us, "index", "0"); wa_node_set_attr(us, "context", "interactive");
    wa_node_add_child(q, wa_node_new("contact")); wa_node_add_child(q, wa_node_new("status"));
    wa_node_add_child(q, wa_node_new("business")); wa_node_add_child(q, wa_node_new("lid"));
    wa_node_add_child(us, q);
    wa_node_t *lst = wa_node_new("list"), *u = wa_node_new("user"), *ct = wa_node_new("contact");
    wa_node_set_attr(u, "jid", jid); wa_node_set_attr(ct, "type", "in");
    wa_node_add_child(u, ct); wa_node_add_child(lst, u); wa_node_add_child(us, lst); wa_node_add_child(iq, us);
    wa_send_node(noise, ws, iq); wa_node_free(iq);
}

static void send_pp_req(noise_ctx_t *noise, ws_tls_t *ws, const char *jid) {
    char iq_id[140]; snprintf(iq_id, sizeof(iq_id), "pp_%s", jid);
    wa_node_t *iq = wa_node_new("iq"), *pic = wa_node_new("picture");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "w:profile:picture"); wa_node_set_attr(iq, "id", iq_id); wa_node_set_attr(iq, "target", jid);
    wa_node_set_attr(pic, "type", "preview"); wa_node_set_attr(pic, "query", "url");
    wa_node_add_child(iq, pic); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

void wa_process_outbox(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess) {
    char l_jid[128] = {0}, pp_jid[128] = {0}, pr_jid[128] = {0};
    outbox_item_t it = {0};
    int has_msg = 0;
    pthread_mutex_lock(&g_q_mu);
    if (g_lookup_box.queued) { snprintf(l_jid, 128, "%s", g_lookup_box.jid); g_lookup_box.queued = 0; }
    if (g_pp_box.queued) { snprintf(pp_jid, 128, "%s", g_pp_box.jid); g_pp_box.queued = 0; }
    if (g_pres_box.queued) { snprintf(pr_jid, 128, "%s", g_pres_box.jid); g_pres_box.queued = 0; }
    if (!g_wa_pending.active && g_outbox.count > 0) {
        it = g_outbox.items[g_outbox.head];
        g_outbox.head = (g_outbox.head + 1) % OUTBOX_CAP; g_outbox.count--; has_msg = 1;
    }
    pthread_mutex_unlock(&g_q_mu);

    if (l_jid[0]) send_usync(noise, ws, l_jid);
    if (pp_jid[0]) send_pp_req(noise, ws, pp_jid);
    if (pr_jid[0]) wa_send_presence_subscribe(noise, ws, pr_jid);
    if (!has_msg) return;
    char jid[160]; snprintf(jid, sizeof(jid), strchr(it.jid, '@') ? "%s" : "%s@s.whatsapp.net", it.jid);
    wa_signal_session_t sig;
    if (session_load_sig(jid, &sig) == 0) {
        if (it.is_media) wa_send_media_file(noise, ws, sess, jid, &sig, it.filepath, it.is_ptt, it.text);
        else wa_send_encrypted_text(noise, ws, sess, jid, &sig, it.text);
        return;
    }
    g_wa_pending.active = 1; g_wa_pending.is_media = it.is_media; g_wa_pending.is_ptt = it.is_ptt;
    snprintf(g_wa_pending.jid, sizeof(g_wa_pending.jid), "%s", jid);
    snprintf(g_wa_pending.text, sizeof(g_wa_pending.text), "%s", it.text);
    snprintf(g_wa_pending.filepath, sizeof(g_wa_pending.filepath), "%s", it.filepath);
    wa_node_t *iq = wa_node_new("iq"), *key = wa_node_new("key"), *usr = wa_node_new("user");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get");
    wa_node_set_attr(iq, "xmlns", "encrypt"); wa_node_set_attr(iq, "id", "getkey_1"); wa_node_set_attr(usr, "jid", jid);
    wa_node_add_child(key, usr); wa_node_add_child(iq, key); wa_send_node(noise, ws, iq); wa_node_free(iq);
}
