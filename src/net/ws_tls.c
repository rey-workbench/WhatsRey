#include "ws_tls.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static int ssl_read_exact(ws_tls_t *ws, uint8_t *dst, size_t len) {
    size_t got = 0;
    if (ws->rx_pos < ws->rx_len) {
        size_t avail = ws->rx_len - ws->rx_pos;
        size_t take = avail < len ? avail : len;
        memcpy(dst, ws->rx_buf + ws->rx_pos, take);
        ws->rx_pos += take;
        got += take;
        if (ws->rx_pos == ws->rx_len) {
            ws->rx_pos = ws->rx_len = 0;
        }
    }
    while (got < len) {
        int n = SSL_read(ws->ssl, dst + got, (int)(len - got));
        if (n <= 0) {
            int err = SSL_get_error(ws->ssl, n);
            if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) continue;
            fprintf(stderr, "[ws] SSL_read returned %d (ssl_err=%d)\n", n, err);
            return -1;
        }
        got += (size_t)n;
    }
    return 0;
}

static int ssl_write_exact(SSL *ssl, const uint8_t *src, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = SSL_write(ssl, src + sent, (int)(len - sent));
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

static int tcp_tls_connect(ws_tls_t *ws, const char *host, uint16_t port) {
    memset(ws, 0, sizeof(*ws));
    ws->sock = -1;

    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%u", port);

    struct addrinfo hints = {0}, *res = NULL, *p = NULL;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port_str, &hints, &res) != 0) return -1;

    for (p = res; p != NULL; p = p->ai_next) {
        int fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd < 0) continue;
        struct timeval tv = {.tv_sec = 15, .tv_usec = 0};
        int ka = 1;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &ka, sizeof(ka));
        if (connect(fd, p->ai_addr, p->ai_addrlen) == 0) {
            ws->sock = fd;
            break;
        }
        close(fd);
    }
    freeaddrinfo(res);
    if (ws->sock < 0) return -1;

    ws->ctx = SSL_CTX_new(TLS_client_method());
    if (!ws->ctx) goto fail;
    SSL_CTX_set_default_verify_paths(ws->ctx);
    SSL_CTX_set_verify(ws->ctx, SSL_VERIFY_PEER, NULL);

    ws->ssl = SSL_new(ws->ctx);
    if (!ws->ssl) goto fail;
    SSL_set_tlsext_host_name(ws->ssl, host);
    SSL_set1_host(ws->ssl, host);
    SSL_set_fd(ws->ssl, ws->sock);
    if (SSL_connect(ws->ssl) != 1) goto fail;
    return 0;

fail:
    ws_tls_close(ws);
    return -1;
}

static int has_crlf(const char *s) {
    return !s || strpbrk(s, "\r\n") != NULL;
}

int tls_http_get(const char *host, uint16_t port, const char *path, uint8_t **body_out, size_t *len_out) {
    if (has_crlf(host) || has_crlf(path)) return -1;
    ws_tls_t ws;
    if (tcp_tls_connect(&ws, host, port) != 0) return -1;

    char req[1024];
    int rlen = snprintf(req, sizeof(req), "GET %s HTTP/1.0\r\nHost: %s\r\n\r\n", path, host);
    if (rlen <= 0 || ssl_write_exact(ws.ssl, (uint8_t *)req, (size_t)rlen) != 0) {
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

int ws_tls_connect(ws_tls_t *ws, const char *host, uint16_t port, const char *path) {
    if (has_crlf(host) || has_crlf(path)) return -1;
    if (tcp_tls_connect(ws, host, port) != 0) return -1;

    uint8_t nonce[16];
    char key_b64[32];
    if (RAND_bytes(nonce, sizeof(nonce)) != 1) goto fail;
    EVP_EncodeBlock((unsigned char *)key_b64, nonce, sizeof(nonce));

    char req[1024];
    int req_len = snprintf(
        req, sizeof(req),
        "GET %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: %s\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "Origin: https://web.whatsapp.com\r\n"
        "User-Agent: Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36\r\n"
        "\r\n",
        path, host, key_b64);
    if (req_len <= 0 || ssl_write_exact(ws->ssl, (uint8_t *)req, (size_t)req_len) != 0)
        goto fail;

    size_t total = 0;
    char *hdr_end = NULL;
    while (total < sizeof(ws->rx_buf) - 1) {
        int n = SSL_read(ws->ssl, ws->rx_buf + total, (int)(sizeof(ws->rx_buf) - 1 - total));
        if (n <= 0) goto fail;
        total += (size_t)n;
        ws->rx_buf[total] = '\0';
        hdr_end = strstr((char *)ws->rx_buf, "\r\n\r\n");
        if (hdr_end) break;
    }
    if (!hdr_end || strncmp((char *)ws->rx_buf, "HTTP/1.1 101", 12) != 0)
        goto fail;

    size_t hdr_bytes = (size_t)((hdr_end + 4) - (char *)ws->rx_buf);
    ws->rx_pos = hdr_bytes;
    ws->rx_len = total;
    struct timeval no_to = {.tv_sec = 0, .tv_usec = 0};
    setsockopt(ws->sock, SOL_SOCKET, SO_RCVTIMEO, &no_to, sizeof(no_to));
    return 0;

fail:
    ws_tls_close(ws);
    return -1;
}

int ws_tls_send_frame(ws_tls_t *ws, uint8_t opcode, const uint8_t *data, size_t len) {
    uint8_t hdr[14];
    size_t hlen = 0;
    hdr[hlen++] = (uint8_t)(0x80 | (opcode & 0x0F));
    if (len <= 125) {
        hdr[hlen++] = (uint8_t)(0x80 | len);
    } else if (len <= 65535) {
        hdr[hlen++] = 0x80 | 126;
        hdr[hlen++] = (uint8_t)((len >> 8) & 0xFF);
        hdr[hlen++] = (uint8_t)(len & 0xFF);
    } else {
        hdr[hlen++] = 0x80 | 127;
        for (int i = 7; i >= 0; --i) {
            hdr[hlen++] = (uint8_t)((len >> (i * 8)) & 0xFF);
        }
    }

    uint8_t mask[4];
    if (RAND_bytes(mask, sizeof(mask)) != 1) return -1;
    memcpy(hdr + hlen, mask, 4);
    hlen += 4;

    uint8_t *frame = malloc(hlen + len);
    if (!frame) return -1;
    memcpy(frame, hdr, hlen);
    for (size_t i = 0; i < len; ++i) {
        frame[hlen + i] = data[i] ^ mask[i & 3];
    }
    int rc = ssl_write_exact(ws->ssl, frame, hlen + len);
    free(frame);
    return rc;
}

int ws_tls_recv_frame(ws_tls_t *ws, uint8_t *opcode_out, uint8_t **data_out, size_t *len_out) {
    uint8_t *acc = NULL;
    size_t acc_len = 0;
    uint8_t first_op = 0;

    for (;;) {
        uint8_t hdr[2];
        if (ssl_read_exact(ws, hdr, 2) != 0) {
            free(acc);
            return -1;
        }
        int fin = (hdr[0] & 0x80) != 0;
        uint8_t op = hdr[0] & 0x0F;
        int masked = (hdr[1] & 0x80) != 0;
        uint64_t plen = hdr[1] & 0x7F;

        if (plen == 126) {
            uint8_t ext[2];
            if (ssl_read_exact(ws, ext, 2) != 0) { free(acc); return -1; }
            plen = ((uint64_t)ext[0] << 8) | ext[1];
        } else if (plen == 127) {
            uint8_t ext[8];
            if (ssl_read_exact(ws, ext, 8) != 0) { free(acc); return -1; }
            plen = 0;
            for (int i = 0; i < 8; ++i) plen = (plen << 8) | ext[i];
        }

        if (plen > 16U * 1024U * 1024U) { free(acc); return -1; }

        uint8_t mask[4] = {0};
        if (masked && ssl_read_exact(ws, mask, 4) != 0) { free(acc); return -1; }

        uint8_t *payload = plen ? malloc((size_t)plen) : NULL;
        if (plen && !payload) { free(acc); return -1; }
        if (plen && ssl_read_exact(ws, payload, (size_t)plen) != 0) {
            free(payload);
            free(acc);
            return -1;
        }
        if (masked) {
            for (size_t i = 0; i < (size_t)plen; ++i) payload[i] ^= mask[i & 3];
        }

        if (op == WS_OP_PING) {
            ws_tls_send_frame(ws, WS_OP_PONG, payload, (size_t)plen);
            free(payload);
            continue;
        }
        if (op == WS_OP_PONG) {
            free(payload);
            continue;
        }
        if (op == WS_OP_CLOSE) {
            uint16_t code = (plen >= 2) ? (uint16_t)(((uint16_t)payload[0] << 8) | payload[1]) : 0;
            fprintf(stderr, "[ws] server sent CLOSE (code=%u, len=%llu)\n", code, (unsigned long long)plen);
            free(payload);
            free(acc);
            return -1;
        }

        if (op != WS_OP_CONT) first_op = op;
        if (plen > 0) {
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

void ws_tls_close(ws_tls_t *ws) {
    if (ws->ssl) {
        SSL_shutdown(ws->ssl);
        SSL_free(ws->ssl);
        ws->ssl = NULL;
    }
    if (ws->ctx) {
        SSL_CTX_free(ws->ctx);
        ws->ctx = NULL;
    }
    if (ws->sock >= 0) {
        close(ws->sock);
        ws->sock = -1;
    }
}
