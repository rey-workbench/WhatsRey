#ifndef NET_INTERNAL_H
#define NET_INTERNAL_H

#include "ws_tls.h"

int net_has_crlf(const char *s);
int net_ssl_read_exact(ws_tls_t *ws, uint8_t *dst, size_t len);
int net_ssl_write_exact(SSL *ssl, const uint8_t *src, size_t len);
int net_tcp_tls_connect(ws_tls_t *ws, const char *host, uint16_t port);

#endif
