#include "noise_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int noise_send_wa_frame(ws_tls_t *ws, int with_intro, const uint8_t *data, size_t len) {
    size_t prefix = (with_intro ? 4 : 0) + 3, pos = 0;
    uint8_t *buf = malloc(prefix + len);
    if (!buf) return -1;
    if (with_intro) { memcpy(buf, NOISE_WA_MAGIC, 4); pos += 4; }
    buf[pos++] = (uint8_t)((len >> 16) & 0xFF);
    buf[pos++] = (uint8_t)((len >> 8) & 0xFF);
    buf[pos++] = (uint8_t)(len & 0xFF);
    if (len > 0) memcpy(buf + pos, data, len);
    int rc = ws_tls_send_frame(ws, WS_OP_BINARY, buf, prefix + len);
    free(buf);
    return rc;
}

int noise_recv_wa_frame(noise_ctx_t *ctx, ws_tls_t *ws, uint8_t **data_out, size_t *len_out) {
    for (;;) {
        size_t avail = ctx->in_len - ctx->in_pos;
        if (avail >= 3) {
            const uint8_t *p = ctx->in_buf + ctx->in_pos;
            size_t flen = ((size_t)p[0] << 16) | ((size_t)p[1] << 8) | p[2];
            if (avail >= 3 + flen) {
                uint8_t *out = malloc(flen ? flen : 1);
                if (!out) return -1;
                if (flen > 0) memcpy(out, p + 3, flen);
                ctx->in_pos += 3 + flen;
                if (ctx->in_pos == ctx->in_len) {
                    if (ctx->in_len > 65536) { free(ctx->in_buf); ctx->in_buf = NULL; }
                    ctx->in_pos = ctx->in_len = 0;
                }
                *data_out = out;
                *len_out = flen;
                return 0;
            }
        }
        uint8_t op = 0, *raw = NULL;
        size_t raw_len = 0;
        if (ws_tls_recv_frame(ws, &op, &raw, &raw_len) != 0) return -1;
        if (ctx->in_pos > 0) {
            if (avail > 0) memmove(ctx->in_buf, ctx->in_buf + ctx->in_pos, avail);
            ctx->in_len = avail;
            ctx->in_pos = 0;
        }
        uint8_t *nb = realloc(ctx->in_buf, ctx->in_len + raw_len);
        if (!nb) { free(raw); return -1; }
        ctx->in_buf = nb;
        if (raw_len > 0) memcpy(ctx->in_buf + ctx->in_len, raw, raw_len);
        ctx->in_len += raw_len;
        free(raw);
    }
}

int noise_send(noise_ctx_t *ctx, ws_tls_t *ws, const uint8_t *pt, size_t pt_len) {
    uint8_t *ct = malloc(pt_len + 16);
    if (!ct) return -1;
    if (noise_aes_gcm_encrypt(ctx->enc_key, ctx->write_counter++, NULL, 0, pt, pt_len, ct) != 0) {
        free(ct);
        return -1;
    }
    int rc = noise_send_wa_frame(ws, 0, ct, pt_len + 16);
    free(ct);
    return rc;
}

int noise_recv(noise_ctx_t *ctx, ws_tls_t *ws, uint8_t **pt_out, size_t *pt_len) {
    uint8_t *ct = NULL;
    size_t ct_len = 0;
    if (noise_recv_wa_frame(ctx, ws, &ct, &ct_len) != 0) {
        fprintf(stderr, "[noise] recv_wa_frame failed\n");
        return -1;
    }
    if (ct_len < 16) { free(ct); return -1; }
    size_t plen = ct_len - 16;
    uint8_t *pt = malloc(plen ? plen : 1);
    if (!pt) { free(ct); return -1; }
    if (noise_aes_gcm_decrypt(ctx->dec_key, ctx->read_counter++, NULL, 0, ct, ct_len, pt) != 0) {
        fprintf(stderr, "[noise] aes-gcm decrypt failed (counter=%llu, ct_len=%zu)\n",
                (unsigned long long)(ctx->read_counter - 1), ct_len);
        free(ct); free(pt);
        return -1;
    }
    free(ct);
    *pt_out = pt;
    *pt_len = plen;
    return 0;
}
