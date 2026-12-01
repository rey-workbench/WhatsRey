#include "wa/internal.h"

#include "proto/wabinary/wabinary.h"
#include "store/store.h"

#include <stdlib.h>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/select.h>
#include <unistd.h>
#endif
#include <time.h>

static volatile int g_reset_req = 0;
#ifndef _WIN32
static int g_wake[2] = {-1, -1};
static void init_wake_pipe(void) {
    if (g_wake[0] >= 0 || pipe(g_wake) != 0) return;
    fcntl(g_wake[0], F_SETFL, O_NONBLOCK); fcntl(g_wake[1], F_SETFL, O_NONBLOCK);
}
void wa_wake_loop(void) { if (g_wake[1] >= 0) { char c = 1; (void)!write(g_wake[1], &c, 1); } }
#else
void wa_wake_loop(void) {}
#endif
void wa_request_reset(void) { __sync_lock_test_and_set(&g_reset_req, 1); wa_wake_loop(); }

int wa_run_event_loop(noise_ctx_t *noise, ws_tls_t *ws, wa_session_t *sess) {
    time_t last_ping = time(NULL);
    time_t last_rx = time(NULL);
#ifndef _WIN32
    init_wake_pipe();
#endif

    for (;;) {
        if (__sync_lock_test_and_set(&g_reset_req, 0)) {
            session_clear(); store_clear();
            return 1;
        }
        wa_process_outbox(noise, ws, sess);

        time_t now = time(NULL);
        if (now - last_ping >= 20) {
            wa_send_ping(noise, ws);
            last_ping = now;
        }
        if (now - last_rx >= 60) {
            wa_emit_state("DISCONNECTED", "ping timeout, retrying");
            return 0;
        }

        if (noise->in_pos >= noise->in_len && ws->rx_pos >= ws->rx_len && SSL_pending(ws->ssl) == 0) {
            fd_set rfds; FD_ZERO(&rfds); FD_SET(ws->sock, &rfds);
            int pf = wa_prefetch_pending();
#ifdef _WIN32
            struct timeval tv = {.tv_sec = 0, .tv_usec = pf ? 100000 : 250000};
            int sel = select(0, &rfds, NULL, NULL, &tv);
#else
            int maxfd = ws->sock;
            if (g_wake[0] >= 0) { FD_SET(g_wake[0], &rfds); if (g_wake[0] > maxfd) maxfd = g_wake[0]; }
            struct timeval tv = {.tv_sec = pf ? 0 : 20, .tv_usec = pf ? 100000 : 0};
            int sel = select(maxfd + 1, &rfds, NULL, NULL, &tv);
            if (sel > 0 && g_wake[0] >= 0 && FD_ISSET(g_wake[0], &rfds)) {
                char buf[64]; while (read(g_wake[0], buf, sizeof(buf)) > 0) {}
                if (!FD_ISSET(ws->sock, &rfds)) continue;
            }
#endif
            if (sel == 0) continue;
            if (sel < 0) return 0;
        }

        uint8_t *pt = NULL;
        size_t pt_len = 0;
        if (noise_recv(noise, ws, &pt, &pt_len) != 0) {
            wa_emit_state("DISCONNECTED", "stream closed, retrying");
            return 0;
        }
        last_rx = time(NULL);

        wa_node_t *node = NULL;
        if (wa_node_decode(pt, pt_len, &node) == 0) {
            int act = wa_handle_node(noise, ws, node, sess);
            wa_node_free(node);
            if (act != 0) {
                free(pt);
                return act;
            }
        } else {
            LOG_W("wab", "decode failed (len=%zu, flags=0x%02x)", pt_len, pt_len ? pt[0] : 0);
        }
        free(pt);
    }
}
