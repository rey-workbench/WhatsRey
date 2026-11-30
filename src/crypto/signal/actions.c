#include "crypto/signal/signal.h"
#include "proto/protobuf/pb.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void wr_u64(pb_buf_t *b, uint32_t fn, uint64_t v) { pb_write_tag(b, fn, 0); pb_write_varint(b, v); }
static int rd_tag(const uint8_t *p, size_t n, size_t *pos, uint32_t *fn, uint8_t *wt) {
    uint64_t t = 0; if (pb_read_varint(p, n, pos, &t) != 0) return -1;
    *fn = (uint32_t)(t >> 3); *wt = (uint8_t)(t & 7); return 0;
}

static void wr_key(pb_buf_t *b, const char *jid, int from_me, const char *id) {
    if (jid && jid[0]) pb_write_string(b, 1, jid);
    wr_u64(b, 2, from_me ? 1 : 0);
    if (id && id[0]) pb_write_string(b, 3, id);
}

int signal_encode_action_msg(int act, const char *remote_jid, int from_me, const char *target_id,
                             const char *arg, uint8_t *out, size_t cap, size_t *out_len) {
    pb_buf_t kb, ib, sb, ob, cb; pb_buf_init(&kb); pb_buf_init(&ib); pb_buf_init(&sb); pb_buf_init(&ob); pb_buf_init(&cb);
    wr_key(&kb, remote_jid, from_me, target_id);
    int rc = 0;
    if (act == 1) {
        pb_write_string(&sb, 1, "");
        if (target_id) pb_write_string(&cb, 1, target_id);
        if (!from_me && remote_jid) pb_write_string(&cb, 2, remote_jid);
        pb_write_bytes(&cb, 3, sb.data, sb.len);
        if (arg) pb_write_string(&ib, 1, arg);
        pb_write_bytes(&ib, 17, cb.data, cb.len);
        pb_write_bytes(&ob, 6, ib.data, ib.len);
    } else if (act == 2) {
        pb_write_bytes(&ib, 1, kb.data, kb.len);
        if (arg) pb_write_string(&ib, 2, arg);
        wr_u64(&ib, 4, (uint64_t)time(NULL) * 1000ULL);
        pb_write_bytes(&ob, 46, ib.data, ib.len);
    } else if (act == 3 || act == 4) {
        pb_write_bytes(&ib, 1, kb.data, kb.len);
        wr_u64(&ib, 2, act == 3 ? 14 : 0);
        if (act == 3 && arg) { pb_write_string(&sb, 1, arg); pb_write_bytes(&ib, 14, sb.data, sb.len); }
        pb_write_bytes(&ob, 12, ib.data, ib.len);
    } else rc = -1;
    if (rc == 0 && ob.len <= cap) { memcpy(out, ob.data, ob.len); *out_len = ob.len; } else rc = -1;
    pb_buf_free(&kb); pb_buf_free(&ib); pb_buf_free(&sb); pb_buf_free(&ob); pb_buf_free(&cb);
    return rc;
}

static void rd_str(const uint8_t *p, size_t n, size_t *pos, char *out, size_t cap) {
    uint64_t l = 0; if (pb_read_varint(p, n, pos, &l) != 0 || *pos + l > n) { *pos = n; return; }
    size_t c = l < cap - 1 ? (size_t)l : cap - 1;
    if (cap) { memcpy(out, p + *pos, c); out[c] = '\0'; }
    *pos += (size_t)l;
}

static int rd_sub(const uint8_t *p, size_t n, size_t *pos, const uint8_t **sub, size_t *slen) {
    uint64_t l = 0; if (pb_read_varint(p, n, pos, &l) != 0 || *pos + l > n) return -1;
    *sub = p + *pos; *slen = (size_t)l; *pos += (size_t)l; return 0;
}

static void parse_key_id(const uint8_t *p, size_t n, char *id, size_t cap) {
    size_t pos = 0; uint32_t fn; uint8_t wt;
    while (pos < n && rd_tag(p, n, &pos, &fn, &wt) == 0) {
        if (fn == 3 && wt == 2) rd_str(p, n, &pos, id, cap);
        else if (pb_skip_field(p, n, &pos, wt) != 0) break;
    }
}

int signal_extract_msg_action(const uint8_t *pb, size_t len, int *act_out, char *target_id,
                              size_t tid_cap, char *arg, size_t arg_cap) {
    *act_out = 0; if (tid_cap) target_id[0] = '\0'; if (arg_cap) arg[0] = '\0';
    size_t pos = 0, sn = 0, kn = 0, cn = 0; uint32_t fn, sfn, cfn; uint8_t wt, swt, cwt;
    const uint8_t *s, *k, *cx; uint64_t ptype = 99;
    while (pos < len && rd_tag(pb, len, &pos, &fn, &wt) == 0) {
        if (wt == 2 && (fn == 6 || fn == 12 || fn == 46) && rd_sub(pb, len, &pos, &s, &sn) == 0) {
            size_t sp = 0;
            while (sp < sn && rd_tag(s, sn, &sp, &sfn, &swt) == 0) {
                if ((fn == 46 || fn == 12) && sfn == 1 && swt == 2 && rd_sub(s, sn, &sp, &k, &kn) == 0) {
                    parse_key_id(k, kn, target_id, tid_cap); if (fn == 46) *act_out = 2;
                } else if (fn == 46 && sfn == 2 && swt == 2) rd_str(s, sn, &sp, arg, arg_cap);
                else if (fn == 12 && sfn == 2 && swt == 0) {
                    pb_read_varint(s, sn, &sp, &ptype); *act_out = (ptype == 0) ? 4 : (ptype == 14 ? 3 : 0);
                } else if (fn == 12 && sfn == 14 && swt == 2 && rd_sub(s, sn, &sp, &k, &kn) == 0)
                    signal_decode_text_msg(k, kn, arg, arg_cap);
                else if (fn == 6 && sfn == 17 && swt == 2 && rd_sub(s, sn, &sp, &cx, &cn) == 0) {
                    size_t cp = 0;
                    while (cp < cn && rd_tag(cx, cn, &cp, &cfn, &cwt) == 0) {
                        if (cfn == 1 && cwt == 2) { rd_str(cx, cn, &cp, target_id, tid_cap); *act_out = 1; }
                        else if (cfn == 3 && cwt == 2 && rd_sub(cx, cn, &cp, &k, &kn) == 0)
                            signal_decode_text_msg(k, kn, arg, arg_cap);
                        else if (pb_skip_field(cx, cn, &cp, cwt) != 0) break;
                    }
                } else if (pb_skip_field(s, sn, &sp, swt) != 0) break;
            }
            if (*act_out) return 0;
        } else if (pb_skip_field(pb, len, &pos, wt) != 0) break;
    }
    return -1;
}
