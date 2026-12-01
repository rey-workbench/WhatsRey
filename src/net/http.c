#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int http_do(const char *method, const char *host, uint16_t port, const char *path,
                   const uint8_t *req_body, size_t req_len,
                   uint8_t **body_out, size_t *len_out, int hops) {
    if (net_has_crlf(host) || net_has_crlf(path)) return -1;
    ws_tls_t ws;
    if (net_tcp_tls_connect(&ws, host, port) != 0) return -1;
    char req[2048];
    int rlen = req_body
        ? snprintf(req, sizeof(req),
                   "%s %s HTTP/1.0\r\nHost: %s\r\nOrigin: https://web.whatsapp.com\r\n"
                   "Content-Type: application/octet-stream\r\nContent-Length: %zu\r\n\r\n",
                   method, path, host, req_len)
        : snprintf(req, sizeof(req), "%s %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: WhatsRey\r\n\r\n", method, path, host);
    if (rlen <= 0 || (size_t)rlen >= sizeof(req) ||
        net_ssl_write_exact(ws.ssl, (uint8_t *)req, (size_t)rlen) != 0 ||
        (req_body && req_len > 0 && net_ssl_write_exact(ws.ssl, req_body, req_len) != 0)) {
        ws_tls_close(&ws); return -1;
    }
    size_t cap = 16384, len = 0; uint8_t *buf = malloc(cap);
    if (!buf) { ws_tls_close(&ws); return -1; }
    for (;;) {
        if (len + 4096 + 1 > cap) {
            if (cap > 64 * 1024 * 1024) { free(buf); ws_tls_close(&ws); return -1; }
            cap *= 2; uint8_t *nb = realloc(buf, cap);
            if (!nb) { free(buf); ws_tls_close(&ws); return -1; }
            buf = nb;
        }
        int n = SSL_read(ws.ssl, buf + len, 4096); if (n <= 0) break; len += (size_t)n;
    }
    ws_tls_close(&ws); buf[len] = '\0';
    uint8_t *hdr_end = (uint8_t *)strstr((char *)buf, "\r\n\r\n");
    char *line_end = strstr((char *)buf, "\r\n");
    if (!hdr_end || !line_end || strncmp((char *)buf, "HTTP/1.", 7) != 0) { free(buf); return -1; }
    *line_end = '\0';
    int is_200 = strstr((char *)buf, " 200 ") != NULL;
    int is_redir = !req_body && hops > 0 && (strstr((char *)buf, " 302 ") || strstr((char *)buf, " 301 ") || strstr((char *)buf, " 307 ") || strstr((char *)buf, " 308 "));
    *line_end = '\r';
    if (is_redir) {
        *hdr_end = '\0';
        const char *loc = strstr((char *)buf, "\nLocation: "); if (!loc) loc = strstr((char *)buf, "\nlocation: ");
        char nhost[256] = {0}, npath[1536] = {0};
        if (loc && sscanf(loc + 11, "https://%255[^/\r\n]%1535[^\r\n]", nhost, npath) >= 1) {
            free(buf); return http_do("GET", nhost, 443, npath[0] ? npath : "/", NULL, 0, body_out, len_out, hops - 1);
        }
        free(buf); return -1;
    }
    if (!is_200) { free(buf); return -1; }
    size_t off = (size_t)(hdr_end + 4 - buf), blen = len - off;
    uint8_t *body = malloc(blen + 1); if (!body) { free(buf); return -1; }
    if (blen > 0) memcpy(body, buf + off, blen);
    body[blen] = '\0'; free(buf); *body_out = body; *len_out = blen; return 0;
}

int tls_http_get(const char *host, uint16_t port, const char *path, uint8_t **body_out, size_t *len_out) {
    return http_do("GET", host, port, path, NULL, 0, body_out, len_out, 4);
}

int tls_http_post(const char *host, uint16_t port, const char *path,
                  const uint8_t *req_body, size_t req_len,
                  uint8_t **resp_out, size_t *resp_len) {
    return http_do("POST", host, port, path, req_body, req_len, resp_out, resp_len, 0);
}

uint32_t tls_http_fetch_wa_ver(const char *host, uint16_t port) {
    if (net_has_crlf(host)) return 0;
    ws_tls_t ws;
    if (net_tcp_tls_connect(&ws, host, port) != 0) return 0;
    char req[512], buf[8192];
    int rlen = snprintf(req, sizeof(req), "HEAD / HTTP/1.0\r\nHost: %s\r\n\r\n", host);
    size_t len = 0;
    if (rlen > 0 && (size_t)rlen < sizeof(req) &&
        net_ssl_write_exact(ws.ssl, (uint8_t *)req, (size_t)rlen) == 0) {
        while (len + 1 < sizeof(buf)) {
            int n = SSL_read(ws.ssl, buf + len, (int)(sizeof(buf) - 1 - len));
            if (n <= 0) break;
            len += (size_t)n;
        }
    }
    ws_tls_close(&ws);
    buf[len] = '\0';
    const char *p = strstr(buf, "cv=");
    if (!p) return 0;
    unsigned long v = strtoul(p + 3, NULL, 10);
    return v > 1000000000UL ? (uint32_t)v : 0;
}
