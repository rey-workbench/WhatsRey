#include "wa/internal.h"
#include "proto/protobuf/pb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void wa_send_history_ondemand(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                              const char *chat_jid, const char *oldest_id,
                              int oldest_from_me, int64_t oldest_ts) {
    if (!sess || !sess->username || !chat_jid || !chat_jid[0] || !oldest_id || !oldest_id[0]) return;
    char me_jid[64];
    snprintf(me_jid, sizeof(me_jid), "%llu@s.whatsapp.net", (unsigned long long)sess->username);
    wa_signal_session_t sig;
    if (session_load_sig(me_jid, &sig) != 0) {
        LOG_W("history", "on-demand skipped: no self signal session (%s)", me_jid);
        return;
    }
    pb_buf_t req, pdo, proto, msg;
    pb_buf_init(&req); pb_buf_init(&pdo); pb_buf_init(&proto); pb_buf_init(&msg);
    int rc = 0;
    rc |= pb_write_string(&req, 1, chat_jid);
    rc |= pb_write_string(&req, 2, oldest_id);
    rc |= pb_write_bool(&req, 3, oldest_from_me != 0);
    rc |= pb_write_u32(&req, 4, 50);
    rc |= pb_write_u64(&req, 5, (uint64_t)(oldest_ts > 0 ? oldest_ts * 1000LL : 0));
    rc |= pb_write_u32(&pdo, 1, 3); /* HISTORY_SYNC_ON_DEMAND */
    rc |= pb_write_bytes(&pdo, 4, req.data, req.len);
    rc |= pb_write_u32(&proto, 2, 16); /* PEER_DATA_OPERATION_REQUEST_MESSAGE */
    rc |= pb_write_bytes(&proto, 16, pdo.data, pdo.len);
    rc |= pb_write_bytes(&msg, 12, proto.data, proto.len);
    uint8_t pad = (uint8_t)(16 - (msg.len % 16));
    uint8_t pbuf[16]; memset(pbuf, pad, pad);
    rc |= pb_buf_append(&msg, pbuf, pad);
    pb_buf_free(&req); pb_buf_free(&pdo); pb_buf_free(&proto);
    if (rc != 0) { pb_buf_free(&msg); return; }

    uint8_t *ct = NULL; size_t ct_len = 0; int is_pkmsg = 0;
    if (signal_encrypt(&sig, &sess->ident_kp, sess->reg_id, msg.data, msg.len, &ct, &ct_len, &is_pkmsg) != 0) {
        pb_buf_free(&msg); return;
    }
    pb_buf_free(&msg);
    session_save_sig(me_jid, &sig);

    char mid[32]; snprintf(mid, sizeof(mid), "3EB0%08X", wa_rand_u32());
    wa_node_t *stz = wa_node_new("message");
    wa_node_set_attr(stz, "id", mid); wa_node_set_attr(stz, "to", me_jid);
    wa_node_set_attr(stz, "type", "text"); wa_node_set_attr(stz, "category", "peer");
    wa_node_t *meta = wa_node_new("meta"); wa_node_set_attr(meta, "appdata", "default");
    wa_node_t *enc = wa_make_bin_node("enc", ct, ct_len);
    wa_node_set_attr(enc, "v", "2"); wa_node_set_attr(enc, "type", is_pkmsg ? "pkmsg" : "msg");
    wa_node_add_child(stz, meta); wa_node_add_child(stz, enc);
    free(ct);
    if (is_pkmsg) {
        uint8_t abuf[1024]; size_t alen = session_load_adv_acc(abuf, sizeof(abuf));
        if (alen > 0) wa_node_add_child(stz, wa_make_bin_node("device-identity", abuf, alen));
    }
    wa_send_node(noise, ws, stz); wa_node_free(stz);
    LOG_I("history", "requested 50 older msgs for %s (before %s)", chat_jid, oldest_id);
}
