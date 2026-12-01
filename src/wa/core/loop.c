#include "wa/internal.h"

#include "proto/wabinary/wabinary.h"
#include "store/store.h"

#include <stdlib.h>
#ifndef _WIN32
#include <sys/select.h>
#endif
#include <time.h>

static volatile int g_reset_req = 0;
void wa_request_reset(void) { __sync_lock_test_and_set(&g_reset_req, 1); }

int wa_run_event_loop(noise_ctx_t *noise, ws_tls_t *ws, wa_session_t *sess) {
    time_t last_ping = time(NULL);
    time_t last_rx = time(NULL);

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
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(ws->sock, &rfds);
            struct timeval tv = {.tv_sec = 0, .tv_usec = 100000};
#ifdef _WIN32
            int sel = select(0, &rfds, NULL, NULL, &tv);
#else
            int sel = select(ws->sock + 1, &rfds, NULL, NULL, &tv);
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
