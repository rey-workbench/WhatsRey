#ifndef WS_TLS_H
#define WS_TLS_H

#include <stddef.h>
#include <stdint.h>
#ifdef _WIN32
#include <winsock2.h>
typedef SOCKET net_socket_t;
#define NET_SOCKET_INVALID INVALID_SOCKET
#else
typedef int net_socket_t;
#define NET_SOCKET_INVALID (-1)
#endif
#include <openssl/ssl.h>

#define WS_OP_CONT   0x0
#define WS_OP_TEXT   0x1
#define WS_OP_BINARY 0x2
#define WS_OP_CLOSE  0x8
#define WS_OP_PING   0x9
#define WS_OP_PONG   0xA

typedef struct {
    net_socket_t sock;
    SSL_CTX *ctx;
    SSL *ssl;
    uint8_t rx_buf[4096];
    size_t rx_pos;
    size_t rx_len;
} ws_tls_t;

int ws_tls_connect(ws_tls_t *ws, const char *host, uint16_t port, const char *path);
int tls_http_get(const char *host, uint16_t port, const char *path, uint8_t **body_out, size_t *len_out);
int tls_http_post(const char *host, uint16_t port, const char *path,
                  const uint8_t *req_body, size_t req_len,
                  uint8_t **resp_out, size_t *resp_len);
uint32_t tls_http_fetch_wa_ver(const char *host, uint16_t port);
int ws_tls_send_frame(ws_tls_t *ws, uint8_t opcode, const uint8_t *data, size_t len);
int ws_tls_recv_frame(ws_tls_t *ws, uint8_t *opcode_out, uint8_t **data_out, size_t *len_out);
void ws_tls_close(ws_tls_t *ws);

#endif
