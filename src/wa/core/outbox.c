#include "wa/internal.h"
#include "store/store.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define OUTBOX_CAP 8

typedef struct {
    int is_media, is_ptt, act, target_from_me;
    char jid[128], text[1024], filepath[512], target_id[96];
} outbox_item_t;
typedef struct { int queued; char jid[128]; } jid_slot_t;

static pthread_mutex_t g_q_mu = PTHREAD_MUTEX_INITIALIZER;
static struct { outbox_item_t items[OUTBOX_CAP]; size_t head, count; } g_outbox = {0};
static jid_slot_t g_lookup_box = {0}, g_pp_box = {0}, g_pres_box = {0}, g_read_box = {0}, g_cs_box = {0}, g_pc_box = {0};
static int g_cs_composing = 0;

static void queue_slot(jid_slot_t *s, const char *jid) {
    pthread_mutex_lock(&g_q_mu);
    snprintf(s->jid, sizeof(s->jid), "%s", jid); s->queued = 1;
    pthread_mutex_unlock(&g_q_mu);
    wa_wake_loop();
}
static void enqueue_msg(const char *jid, const char *text, const char *filepath,
                        int is_media, int is_ptt, int act, const char *tid, int fme) {
    pthread_mutex_lock(&g_q_mu);
    if (g_outbox.count < OUTBOX_CAP) {
        outbox_item_t *it = &g_outbox.items[(g_outbox.head + g_outbox.count) % OUTBOX_CAP];
        memset(it, 0, sizeof(*it));
        it->is_media = is_media; it->is_ptt = is_ptt; it->act = act; it->target_from_me = fme;
        snprintf(it->jid, sizeof(it->jid), "%s", jid);
        if (text) snprintf(it->text, sizeof(it->text), "%s", text);
        if (filepath) snprintf(it->filepath, sizeof(it->filepath), "%s", filepath);
        if (tid) snprintf(it->target_id, sizeof(it->target_id), "%s", tid);
        g_outbox.count++;
    }
    pthread_mutex_unlock(&g_q_mu);
    wa_wake_loop();
}
void wa_on_ui_send(const char *jid, const char *text) { enqueue_msg(jid, text, NULL, 0, 0, 0, NULL, 0); }
void wa_on_ui_action(const char *jid, int act, const char *tid, int fme, const char *arg) { enqueue_msg(jid, arg, NULL, 0, 0, act, tid, fme); }
void wa_on_ui_send_media(const char *jid, const char *filepath, int is_ptt, const char *cap) { enqueue_msg(jid, cap, filepath, 1, is_ptt, 0, NULL, 0); }
void wa_on_ui_lookup(const char *jid) { queue_slot(&g_lookup_box, jid); }
void wa_on_ui_pp(const char *jid) { queue_slot(&g_pp_box, jid); }
void wa_on_ui_presence(const char *jid) { queue_slot(&g_pres_box, jid); }
void wa_on_ui_read(const char *jid) { store_mark_read(jid); queue_slot(&g_read_box, jid); }
void wa_on_ui_pair_code(const char *phone) { queue_slot(&g_pc_box, phone); }
void wa_on_ui_chatstate(const char *jid, int comp) {
    pthread_mutex_lock(&g_q_mu);
    snprintf(g_cs_box.jid, sizeof(g_cs_box.jid), "%s", jid); g_cs_box.queued = 1; g_cs_composing = comp;
    pthread_mutex_unlock(&g_q_mu);
    wa_wake_loop();
}
void wa_process_outbox(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess) {
    char l_jid[128] = {0}, pp_jid[128] = {0}, pr_jid[128] = {0}, rd_jid[128] = {0}, cs_jid[128] = {0}, pc_ph[128] = {0};
    outbox_item_t it = {0};
    int has_msg = 0, cs_comp = 0;
    pthread_mutex_lock(&g_q_mu);
    if (g_lookup_box.queued) { snprintf(l_jid, 128, "%s", g_lookup_box.jid); g_lookup_box.queued = 0; }
    if (g_pp_box.queued) { snprintf(pp_jid, 128, "%s", g_pp_box.jid); g_pp_box.queued = 0; }
    if (g_pres_box.queued) { snprintf(pr_jid, 128, "%s", g_pres_box.jid); g_pres_box.queued = 0; }
    if (g_read_box.queued) { snprintf(rd_jid, 128, "%s", g_read_box.jid); g_read_box.queued = 0; }
    if (g_cs_box.queued) { snprintf(cs_jid, 128, "%s", g_cs_box.jid); cs_comp = g_cs_composing; g_cs_box.queued = 0; }
    if (g_pc_box.queued) { snprintf(pc_ph, 128, "%s", g_pc_box.jid); g_pc_box.queued = 0; }
    if (!g_wa_pending.active && g_outbox.count > 0) {
        it = g_outbox.items[g_outbox.head];
        g_outbox.head = (g_outbox.head + 1) % OUTBOX_CAP; g_outbox.count--; has_msg = 1;
    }
    pthread_mutex_unlock(&g_q_mu);
    if (l_jid[0]) { if (strstr(l_jid, "@g.us")) wa_send_group_meta(noise, ws, l_jid); else wa_send_usync(noise, ws, l_jid); }
    if (pp_jid[0]) wa_send_pp_req(noise, ws, pp_jid);
    if (pr_jid[0]) { wa_send_presence_subscribe(noise, ws, pr_jid); if (!l_jid[0] && strstr(pr_jid, "@s.whatsapp.net")) wa_send_usync(noise, ws, pr_jid); }
    if (rd_jid[0]) wa_send_read_receipts(noise, ws, rd_jid);
    if (cs_jid[0]) wa_send_chatstate(noise, ws, sess, cs_jid, cs_comp);
    if (pc_ph[0]) wa_request_pairing_code(noise, ws, sess, pc_ph);
    wa_prefetch_tick(noise, ws);
    if (!has_msg) return;
    const char *rj = strstr(it.jid, "@lid") ? hist_resolve_jid(it.jid) : it.jid;
    char jid[160]; snprintf(jid, sizeof(jid), strchr(rj, '@') ? "%s" : "%s@s.whatsapp.net", rj);
    if (it.act == 5) { wa_send_history_ondemand(noise, ws, sess, jid, it.target_id, it.target_from_me, strtoll(it.text, NULL, 10)); return; } else if (it.act >= 6 && it.act <= 10) { wa_handle_chat_ctl(noise, ws, jid, it.act, it.target_id, it.target_from_me, it.text); return; }
    if (strcmp(jid, "status@broadcast") == 0 && !it.is_media && !it.act) { wa_send_status_text(noise, ws, sess, it.text); return; }
    if (strstr(jid, "@g.us")) { if (it.act > 0) wa_send_group_action(noise, ws, sess, jid, it.act, it.target_id, it.target_from_me, it.text); else if (it.is_media) wa_send_media_file(noise, ws, sess, jid, NULL, it.filepath, it.is_ptt, it.text); else wa_send_group_text(noise, ws, sess, jid, it.text); return; }
    wa_signal_session_t sig;
    if (session_load_sig(jid, &sig) == 0) { wa_md_fetch_devs(noise, ws, jid);
        if (it.act < 0) wa_resend_encrypted_text(noise, ws, sess, jid, &sig, it.target_id, it.text);
        else if (it.act) wa_send_encrypted_action(noise, ws, sess, jid, &sig, it.act, it.target_id, it.target_from_me, it.text);
        else if (it.is_media) wa_send_media_file(noise, ws, sess, jid, &sig, it.filepath, it.is_ptt, it.text);
        else wa_send_encrypted_text(noise, ws, sess, jid, &sig, it.text);
        return;
    }
    const char *kjid = hist_pn_to_lid(jid); if (!kjid) kjid = jid;
    LOG_I("wa", "getkey_1 jid=%s", kjid); g_wa_pending.active = 1; g_wa_pending.is_media = it.is_media; g_wa_pending.is_ptt = it.is_ptt;
    snprintf(g_wa_pending.resend_id, sizeof(g_wa_pending.resend_id), "%.63s", it.act < 0 ? it.target_id : "");
    snprintf(g_wa_pending.jid, sizeof(g_wa_pending.jid), "%s", jid); snprintf(g_wa_pending.text, sizeof(g_wa_pending.text), "%s", it.text); snprintf(g_wa_pending.filepath, sizeof(g_wa_pending.filepath), "%s", it.filepath);
    wa_node_t *iq = wa_node_new("iq"), *key = wa_node_new("key"), *usr = wa_node_new("user");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "get"); wa_node_set_attr(iq, "xmlns", "encrypt"); wa_node_set_attr(iq, "id", "getkey_1");
    wa_node_set_attr(usr, "jid", kjid); wa_node_add_child(key, usr); wa_node_add_child(iq, key); wa_send_node(noise, ws, iq); wa_node_free(iq);
}
