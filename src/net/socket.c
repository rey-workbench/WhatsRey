#include "internal.h"
#ifdef _WIN32
#include <limits.h>
#include <ws2tcpip.h>
#else
#include <netdb.h>
#include <sys/time.h>
#include <unistd.h>
#endif
#include <stdio.h>

#ifdef _WIN32
static INIT_ONCE winsock_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK start_winsock(PINIT_ONCE once, PVOID arg, PVOID *ctx) {
    (void)once; (void)arg; (void)ctx;
    WSADATA data;
    return WSAStartup(MAKEWORD(2, 2), &data) == 0;
}
#endif

void net_socket_close(net_socket_t fd) {
#ifdef _WIN32
    closesocket(fd);
#else
    close(fd);
#endif
}

static void set_timeout(net_socket_t fd, int option, unsigned int seconds) {
#ifdef _WIN32
    DWORD timeout = seconds * 1000;
#else
    struct timeval timeout = {.tv_sec = seconds, .tv_usec = 0};
#endif
    setsockopt(fd, SOL_SOCKET, option, (const char *)&timeout, sizeof(timeout));
}

void net_socket_clear_recv_timeout(net_socket_t fd) {
    set_timeout(fd, SO_RCVTIMEO, 0);
}

net_socket_t net_socket_connect(const char *host, uint16_t port) {
#ifdef _WIN32
    if (!InitOnceExecuteOnce(&winsock_once, start_winsock, NULL, NULL))
        return NET_SOCKET_INVALID;
#endif
    char service[16];
    snprintf(service, sizeof(service), "%u", port);
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *peers;
    if (getaddrinfo(host, service, &hints, &peers) != 0) return NET_SOCKET_INVALID;

    net_socket_t connected = NET_SOCKET_INVALID;
    for (const struct addrinfo *p = peers; p; p = p->ai_next) {
        net_socket_t fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd == NET_SOCKET_INVALID) continue;
#ifdef _WIN32
        /* SSL_set_fd accepts int even though Winsock SOCKET is pointer-sized. */
        if (fd > INT_MAX) { net_socket_close(fd); continue; }
#endif
        set_timeout(fd, SO_RCVTIMEO, 15);
        set_timeout(fd, SO_SNDTIMEO, 15);
        int keepalive = 1;
        setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, (const char *)&keepalive, sizeof(keepalive));
        if (connect(fd, p->ai_addr, p->ai_addrlen) == 0) {
            connected = fd;
            break;
        }
        net_socket_close(fd);
    }
    freeaddrinfo(peers);
    return connected;
}
