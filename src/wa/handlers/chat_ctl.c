#include "wa/internal.h"
#include "proto/protobuf/pb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
int as_encrypt_rec(const char *idx, const uint8_t *pt, size_t pt_len, pb_buf_t *rec);

void wa_send_block(noise_ctx_t *noise, ws_tls_t *ws, const char *jid, int block) {
    if (!jid || !jid[0]) return;
    char id[32]; snprintf(id, sizeof(id), "blk_%08X", wa_rand_u32());
    wa_node_t *iq = wa_node_new("iq"), *it = wa_node_new("item");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "blocklist"); wa_node_set_attr(iq, "id", id);
    wa_node_set_attr(it, "action", block ? "block" : "unblock");
    wa_node_set_attr(it, "jid", jid);
    wa_node_add_child(iq, it); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

void wa_send_ephemeral(noise_ctx_t *noise, ws_tls_t *ws, const char *jid, uint32_t expiration) {
    if (!jid || !jid[0]) return;
    char id[32], exp_s[16]; snprintf(id, sizeof(id), "eph_%08X", wa_rand_u32());
    snprintf(exp_s, sizeof(exp_s), "%u", expiration);
    wa_node_t *iq = wa_node_new("iq"), *ep = wa_node_new("ephemeral");
    wa_node_set_attr(iq, "to", jid); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", strstr(jid, "@g.us") ? "w:g2" : "ephemeral");
    wa_node_set_attr(iq, "id", id);
    wa_node_set_attr(ep, "expiration", exp_s);
    wa_node_add_child(iq, ep); wa_send_node(noise, ws, iq); wa_node_free(iq);
}

/* kind: 1=mute, 2=pin, 3=star, 4=archive */
void wa_send_appstate_patch(noise_ctx_t *noise, ws_tls_t *ws, int kind,
                            const char *jid, const char *msg_id, int from_me, int on) {
    if (!jid || !jid[0]) return;
    pb_buf_t act, val, idx_b, rec, mut, patch;
    pb_buf_init(&act); pb_buf_init(&val); pb_buf_init(&idx_b);
    pb_buf_init(&rec); pb_buf_init(&mut); pb_buf_init(&patch);
    char idx[256];
    const char *col = (kind == 1 || kind == 3) ? "regular_high" : "regular_low";
    uint64_t ts = (uint64_t)time(NULL) * 1000ULL;
    if (kind == 1) {
        snprintf(idx, sizeof(idx), "[\"mute\",\"%s\"]", jid);
        pb_write_u64(&act, 1, on ? 1 : 0);
        if (on) pb_write_u64(&act, 2, ts + 8ULL * 3600ULL * 1000ULL);
        pb_write_bytes(&val, 4, act.data, act.len);
    } else if (kind == 2) {
        snprintf(idx, sizeof(idx), "[\"pin_v1\",\"%s\"]", jid);
        pb_write_u64(&act, 1, on ? 1 : 0);
        pb_write_bytes(&val, 5, act.data, act.len);
    } else if (kind == 3 && msg_id && msg_id[0]) {
        snprintf(idx, sizeof(idx), "[\"star\",\"%s\",\"%s\",\"%d\",\"0\"]", jid, msg_id, from_me ? 1 : 0);
        pb_write_u64(&act, 1, on ? 1 : 0);
        pb_write_bytes(&val, 2, act.data, act.len);
    } else if (kind == 4) {
        snprintf(idx, sizeof(idx), "[\"archive\",\"%s\"]", jid);
        pb_write_u64(&act, 1, on ? 1 : 0);
        pb_write_bytes(&val, 17, act.data, act.len);
    } else {
        pb_buf_free(&act); pb_buf_free(&val); pb_buf_free(&idx_b);
        pb_buf_free(&rec); pb_buf_free(&mut); pb_buf_free(&patch);
        return;
    }
    pb_write_u64(&val, 1, ts); pb_write_string(&idx_b, 1, idx); pb_write_bytes(&idx_b, 2, val.data, val.len);
    pb_write_u64(&mut, 1, 0); /* SET */
    if (as_encrypt_rec(idx, idx_b.data, idx_b.len, &rec) == 0) pb_write_bytes(&mut, 2, rec.data, rec.len);
    else pb_write_bytes(&mut, 2, idx_b.data, idx_b.len);
    pb_write_bytes(&patch, 2, mut.data, mut.len);

    char id[32]; snprintf(id, sizeof(id), "asp_%08X", wa_rand_u32());
    wa_node_t *iq = wa_node_new("iq"), *sy = wa_node_new("sync"), *cn = wa_node_new("collection");
    wa_node_set_attr(iq, "to", "s.whatsapp.net"); wa_node_set_attr(iq, "type", "set");
    wa_node_set_attr(iq, "xmlns", "w:sync:app:state"); wa_node_set_attr(iq, "id", id);
    wa_node_set_attr(cn, "name", col); wa_node_set_attr(cn, "return_snapshot", "false");
    wa_node_add_child(cn, wa_make_bin_node("patch", patch.data, patch.len));
    wa_node_add_child(sy, cn); wa_node_add_child(iq, sy);
    wa_send_node(noise, ws, iq); wa_node_free(iq);

    pb_buf_free(&act); pb_buf_free(&val); pb_buf_free(&idx_b);
    pb_buf_free(&rec); pb_buf_free(&mut); pb_buf_free(&patch);
}

/* ponytail: plaintext AppState patch; add AES-CBC + LTHash/MAC if server rejects */
void wa_handle_chat_ctl(noise_ctx_t *n, ws_tls_t *w, const char *jid, int act, const char *tid, int fme, const char *arg) {
    if (act == 6) wa_send_appstate_patch(n, w, 1, jid, NULL, 0, fme);
    else if (act == 7) wa_send_ephemeral(n, w, jid, (uint32_t)strtoul(arg ? arg : "0", NULL, 10));
    else if (act == 8) wa_send_block(n, w, jid, fme);
    else if (act == 9) wa_send_appstate_patch(n, w, 4, jid, tid, fme, 1);
    else if (act == 10 && strstr(jid, "@g.us") && arg && arg[0]) {
        wa_node_t *iq = wa_node_new("iq"), *s = wa_make_bin_node("subject", (const uint8_t *)arg, strlen(arg));
        wa_node_set_attr(iq, "to", jid); wa_node_set_attr(iq, "type", "set"); wa_node_set_attr(iq, "xmlns", "w:g2"); wa_node_set_attr(iq, "id", "g2_sub");
        wa_node_add_child(iq, s); wa_send_node(n, w, iq); wa_node_free(iq);
    }
}
