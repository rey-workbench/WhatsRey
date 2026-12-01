#ifndef NET_INTERNAL_H
#define NET_INTERNAL_H

#include "net.h"
#include "config/app.h"

net_socket_t net_socket_connect(const char *host, uint16_t port);
void net_socket_close(net_socket_t fd);
void net_socket_clear_recv_timeout(net_socket_t fd);
int net_has_crlf(const char *s);
int net_ssl_read_exact(ws_tls_t *ws, uint8_t *dst, size_t len);
int net_ssl_write_exact(SSL *ssl, const uint8_t *src, size_t len);
int net_tcp_tls_connect(ws_tls_t *ws, const char *host, uint16_t port);

#endif
