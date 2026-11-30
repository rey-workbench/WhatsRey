#include "internal.h"
#include "config/log.h"

#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int net_has_crlf(const char *s) {
    return !s || strpbrk(s, "\r\n") != NULL;
}

int net_ssl_read_exact(ws_tls_t *ws, uint8_t *dst, size_t len) {
    size_t got = 0;
    if (ws->rx_pos < ws->rx_len) {
        size_t avail = ws->rx_len - ws->rx_pos;
        size_t take = avail < len ? avail : len;
        memcpy(dst, ws->rx_buf + ws->rx_pos, take);
        ws->rx_pos += take;
        got += take;
        if (ws->rx_pos == ws->rx_len) ws->rx_pos = ws->rx_len = 0;
    }
    while (got < len) {
        int n = SSL_read(ws->ssl, dst + got, (int)(len - got));
        if (n <= 0) {
            int err = SSL_get_error(ws->ssl, n);
            if (err == SSL_ERROR_WANT_READ || err == SSL_ERROR_WANT_WRITE) continue;
            LOG_E("net", "SSL_read failed (ret=%d, err=%d)", n, err);
            return -1;
        }
        got += (size_t)n;
    }
    return 0;
}

int net_ssl_write_exact(SSL *ssl, const uint8_t *src, size_t len) {
    size_t sent = 0;
    while (sent < len) {
        int n = SSL_write(ssl, src + sent, (int)(len - sent));
        if (n <= 0) return -1;
        sent += (size_t)n;
    }
    return 0;
}

int net_tcp_tls_connect(ws_tls_t *ws, const char *host, uint16_t port) {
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
        if (connect(fd, p->ai_addr, p->ai_addrlen) == 0) { ws->sock = fd; break; }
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

void ws_tls_close(ws_tls_t *ws) {
    if (ws->ssl) { SSL_shutdown(ws->ssl); SSL_free(ws->ssl); ws->ssl = NULL; }
    if (ws->ctx) { SSL_CTX_free(ws->ctx); ws->ctx = NULL; }
    if (ws->sock >= 0) { close(ws->sock); ws->sock = -1; }
}
