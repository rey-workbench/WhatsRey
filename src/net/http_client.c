#include "net_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int tls_http_get(const char *host, uint16_t port, const char *path, uint8_t **body_out, size_t *len_out) {
    if (net_has_crlf(host) || net_has_crlf(path)) return -1;
    ws_tls_t ws;
    if (net_tcp_tls_connect(&ws, host, port) != 0) return -1;

    char req[1024];
    int rlen = snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", path, host);
    if (rlen <= 0 || net_ssl_write_exact(ws.ssl, (uint8_t *)req, (size_t)rlen) != 0) {
        ws_tls_close(&ws);
        return -1;
    }

    size_t cap = 16384, len = 0;
    uint8_t *buf = malloc(cap);
    if (!buf) { ws_tls_close(&ws); return -1; }
    for (;;) {
        if (len + 4096 + 1 > cap) {
            if (cap > 64 * 1024 * 1024) { free(buf); ws_tls_close(&ws); return -1; }
            cap *= 2;
            uint8_t *nb = realloc(buf, cap);
            if (!nb) { free(buf); ws_tls_close(&ws); return -1; }
            buf = nb;
        }
        int n = SSL_read(ws.ssl, buf + len, 4096);
        if (n <= 0) break;
        len += (size_t)n;
    }
    ws_tls_close(&ws);
    buf[len] = '\0';

    uint8_t *hdr_end = (uint8_t *)strstr((char *)buf, "\r\n\r\n");
    char *line_end = strstr((char *)buf, "\r\n");
    if (!hdr_end || !line_end || strncmp((char *)buf, "HTTP/1.", 7) != 0) {
        free(buf);
        return -1;
    }
    *line_end = '\0';
    int is_200 = strstr((char *)buf, " 200 ") != NULL;
    *line_end = '\r';
    if (!is_200) { free(buf); return -1; }

    size_t off = (size_t)(hdr_end + 4 - buf);
    size_t blen = len - off;
    uint8_t *body = malloc(blen ? blen : 1);
    if (!body) { free(buf); return -1; }
    if (blen > 0) memcpy(body, buf + off, blen);
    free(buf);
    *body_out = body;
    *len_out = blen;
    return 0;
}
