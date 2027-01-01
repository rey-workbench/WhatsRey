#include "internal.h"
#include "config/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ws_tls_recv_frame(ws_tls_t *ws, uint8_t *opcode_out, uint8_t **data_out, size_t *len_out) {
    uint8_t *acc = NULL;
    size_t acc_len = 0;
    uint8_t first_op = 0;

    for (;;) {
        uint8_t hdr[2];
        if (net_ssl_read_exact(ws, hdr, 2) != 0) { free(acc); return -1; }
        int fin = (hdr[0] & 0x80) != 0;
        uint8_t op = hdr[0] & 0x0F;
        int masked = (hdr[1] & 0x80) != 0;
        uint64_t plen = hdr[1] & 0x7F;

        if (plen == 126) {
            uint8_t ext[2];
            if (net_ssl_read_exact(ws, ext, 2) != 0) { free(acc); return -1; }
            plen = ((uint64_t)ext[0] << 8) | ext[1];
        } else if (plen == 127) {
            uint8_t ext[8];
            if (net_ssl_read_exact(ws, ext, 8) != 0) { free(acc); return -1; }
            plen = 0;
            for (int i = 0; i < 8; ++i) plen = (plen << 8) | ext[i];
        }
        if (plen > 16U * 1024U * 1024U) { free(acc); return -1; }

        uint8_t mask[4] = {0};
        if (masked && net_ssl_read_exact(ws, mask, 4) != 0) { free(acc); return -1; }

        uint8_t *payload = plen ? malloc((size_t)plen) : NULL;
        if (plen && !payload) { free(acc); return -1; }
        if (plen && net_ssl_read_exact(ws, payload, (size_t)plen) != 0) {
            free(payload); free(acc); return -1;
        }
        if (masked) {
            for (size_t i = 0; i < (size_t)plen; ++i) payload[i] ^= mask[i & 3];
        }

        if (op == WS_OP_PING) {
            ws_tls_send_frame(ws, WS_OP_PONG, payload, (size_t)plen);
            free(payload);
            continue;
        }
        if (op == WS_OP_PONG) { free(payload); continue; }
        if (op == WS_OP_CLOSE) {
            uint16_t code = (plen >= 2) ? (uint16_t)(((uint16_t)payload[0] << 8) | payload[1]) : 0;
            LOG_W("ws", "server closed connection (code=%u, len=%llu)", code, (unsigned long long)plen);
            free(payload); free(acc); return -1;
        }

        if (op != WS_OP_CONT) first_op = op;
        if (plen > 0) {
            if (acc_len + (size_t)plen > 32U * 1024U * 1024U) { free(payload); free(acc); return -1; }
            uint8_t *tmp = realloc(acc, acc_len + (size_t)plen);
            if (!tmp) { free(payload); free(acc); return -1; }
            acc = tmp;
            memcpy(acc + acc_len, payload, (size_t)plen);
            acc_len += (size_t)plen;
        }
        free(payload);

        if (fin) {
            *opcode_out = first_op;
            *data_out = acc;
            *len_out = acc_len;
            return 0;
        }
    }
}
