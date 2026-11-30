#include "net_internal.h"

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>

int ws_tls_connect(ws_tls_t *ws, const char *host, uint16_t port, const char *path) {
    if (net_has_crlf(host) || net_has_crlf(path)) return -1;
    if (net_tcp_tls_connect(ws, host, port) != 0) return -1;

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
    if (req_len <= 0 || net_ssl_write_exact(ws->ssl, (uint8_t *)req, (size_t)req_len) != 0)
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
    if (!hdr_end || strncmp((char *)ws->rx_buf, "HTTP/1.1 101", 12) != 0) goto fail;

    ws->rx_pos = (size_t)((hdr_end + 4) - (char *)ws->rx_buf);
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
        for (int i = 7; i >= 0; --i) hdr[hlen++] = (uint8_t)((len >> (i * 8)) & 0xFF);
    }

    uint8_t mask[4];
    if (RAND_bytes(mask, sizeof(mask)) != 1) return -1;
    memcpy(hdr + hlen, mask, 4);
    hlen += 4;

    uint8_t *frame = malloc(hlen + len);
    if (!frame) return -1;
    memcpy(frame, hdr, hlen);
    for (size_t i = 0; i < len; ++i) frame[hlen + i] = data[i] ^ mask[i & 3];
    int rc = net_ssl_write_exact(ws->ssl, frame, hlen + len);
    free(frame);
    return rc;
}
