#include "internal.h"
#include "config/log.h"

#include <string.h>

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
    ws->sock = net_socket_connect(host, port);
    if (ws->sock == NET_SOCKET_INVALID) return -1;

    ws->ctx = SSL_CTX_new(TLS_client_method());
    if (!ws->ctx) goto fail;
#ifdef _WIN32
    if (SSL_CTX_load_verify_store(ws->ctx, "org.openssl.winstore:") != 1) goto fail;
#else
    SSL_CTX_set_default_verify_paths(ws->ctx);
#endif
    SSL_CTX_set_verify(ws->ctx, SSL_VERIFY_PEER, NULL);
    ws->ssl = SSL_new(ws->ctx);
    if (!ws->ssl) goto fail;
    SSL_set_tlsext_host_name(ws->ssl, host);
    if (X509_VERIFY_PARAM_set1_host(SSL_get0_param(ws->ssl), host, 0) != 1) goto fail;
    if (SSL_set_fd(ws->ssl, (int)ws->sock) != 1) goto fail;
    if (SSL_connect(ws->ssl) != 1) goto fail;
    return 0;
fail:
    ws_tls_close(ws);
    return -1;
}

void ws_tls_close(ws_tls_t *ws) {
    if (ws->ssl) { SSL_shutdown(ws->ssl); SSL_free(ws->ssl); ws->ssl = NULL; }
    if (ws->ctx) { SSL_CTX_free(ws->ctx); ws->ctx = NULL; }
    if (ws->sock != NET_SOCKET_INVALID) {
        net_socket_close(ws->sock);
        ws->sock = NET_SOCKET_INVALID;
    }
}
