#include "crypto/noise.h"
#include "net/ws_tls.h"
#include "proto/pb.h"
#include "proto/wabinary.h"
#include "store/session.h"
#include "store/store.h"
#include "ui/ui_gtk.h"
#include "wa/wa.h"

#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    const char *host;
    uint16_t port;
    const char *path;
} wa_args_t;

static int build_handshake_payload(const wa_session_t *sess, int has_session, pb_buf_t *payload) {
    pb_buf_init(payload);
    if (has_session) {
        return pb_encode_client_payload_login(sess->username, sess->device, payload);
    }
    wa_reg_data_t reg = {0};
    reg.reg_id = sess->reg_id;
    memcpy(reg.identity_pub, sess->ident_kp.pub, 32);
    reg.skey_id = sess->skey_id;
    memcpy(reg.skey_pub, sess->skey_kp.pub, 32);
    uint8_t skey_msg[33];
    skey_msg[0] = 0x05;
    memcpy(skey_msg + 1, sess->skey_kp.pub, 32);
    if (noise_xeddsa_sign(sess->ident_kp.priv, skey_msg, sizeof(skey_msg), reg.skey_sig) != 0) {
        return -1;
    }
    return pb_encode_client_payload_reg(&reg, payload);
}

static void *wa_worker(void *arg) {
    wa_args_t *wa = arg;
    int backoff = 1;
    for (;;) {
        int need_reconnect = 0;
        wa_emit_state("CONNECTING", "");

        wa_session_t sess = {0};
        int has_session = (session_load(&sess) == 0 && sess.username != 0);
        if (!has_session) {
            store_clear();
            wa_emit_refresh();
            sess.magic = WA_SESSION_MAGIC;
            sess.version = 1;
            if (noise_x25519_keygen(&sess.noise_kp) != 0 ||
                noise_x25519_keygen(&sess.ident_kp) != 0 ||
                noise_x25519_keygen(&sess.skey_kp) != 0 ||
                RAND_bytes(sess.adv_secret, sizeof(sess.adv_secret)) != 1) {
                wa_emit_state("ERROR", "keygen failed");
                return NULL;
            }
            sess.reg_id = (wa_rand_u32() % 16380) + 1;
            sess.skey_id = (wa_rand_u32() & 0xFFFFFF) | 1;
        } else {
            printf("loaded %s (username=%llu, device=%u)\n", WA_SESSION_FILE,
                   (unsigned long long)sess.username, sess.device);
        }

        pb_buf_t payload;
        if (build_handshake_payload(&sess, has_session, &payload) != 0) {
            pb_buf_free(&payload);
            return NULL;
        }

        ws_tls_t ws;
        if (ws_tls_connect(&ws, wa->host, wa->port, wa->path) != 0) {
            pb_buf_free(&payload);
            wa_emit_state("DISCONNECTED", "ws_tls_connect failed, retrying");
            sleep((unsigned int)backoff);
            backoff = backoff < 32 ? backoff * 2 : 32;
            continue;
        }

        noise_ctx_t noise;
        if (noise_handshake(&noise, &ws, &sess.noise_kp, payload.data, payload.len) != 0) {
            pb_buf_free(&payload);
            noise_free(&noise);
            noise_free(&noise);
        ws_tls_close(&ws);
        OPENSSL_cleanse(&sess, sizeof(sess));
            wa_emit_state("DISCONNECTED", "noise_handshake failed, retrying");
            sleep((unsigned int)backoff);
            backoff = backoff < 32 ? backoff * 2 : 32;
            continue;
        }
        pb_buf_free(&payload);
        backoff = 1;

        if (has_session) {
            wa_emit_state("AUTHENTICATING", "");
        }

        time_t last_ping = time(NULL);
        time_t last_rx = time(NULL);

        for (;;) {
            wa_process_outbox(&noise, &ws, &sess);

            time_t now = time(NULL);
            if (now - last_ping >= 20) {
                wa_send_ping(&noise, &ws);
                last_ping = now;
            }
            if (now - last_rx >= 60) {
                wa_emit_state("DISCONNECTED", "ping timeout, retrying");
                break;
            }

            if (noise.in_pos >= noise.in_len && ws.rx_pos >= ws.rx_len && SSL_pending(ws.ssl) == 0) {
                fd_set rfds;
                FD_ZERO(&rfds);
                FD_SET(ws.sock, &rfds);
                struct timeval tv = {.tv_sec = 0, .tv_usec = 100000};
                int sel = select(ws.sock + 1, &rfds, NULL, NULL, &tv);
                if (sel == 0) continue;
                if (sel < 0) break;
            }

            uint8_t *pt = NULL;
            size_t pt_len = 0;
            if (noise_recv(&noise, &ws, &pt, &pt_len) != 0) {
                wa_emit_state("DISCONNECTED", "stream closed, retrying");
                break;
            }
            last_rx = time(NULL);
            wa_node_t *node = NULL;
            if (wa_node_decode(pt, pt_len, &node) == 0) {
                int act = wa_handle_node(&noise, &ws, node, &sess);
                wa_node_free(node);
                if (act == 1) {
                    need_reconnect = 1;
                    free(pt);
                    break;
                }
            }
            free(pt);
        }

        noise_free(&noise);
        ws_tls_close(&ws);
        OPENSSL_cleanse(&sess, sizeof(sess));
        if (need_reconnect) {
            backoff = 1;
            sleep(1);
        } else {
            sleep((unsigned int)backoff);
            backoff = backoff < 32 ? backoff * 2 : 32;
        }
    }
    return NULL;
}

static void cli_on_state(const char *state, const char *detail) {
    printf("[STATE] %s %s\n", state, detail ? detail : "");
}

static void cli_on_log(const char *line) {
    printf("[LOG] %s\n", line);
}

int main(int argc, char **argv) {
    wa_args_t wa = {.host = "web.whatsapp.com", .port = 443, .path = "/ws/chat"};
    int cli_mode = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [--cli] [host] [port]\n", argv[0]);
            return 0;
        } else if (strcmp(argv[i], "--cli") == 0) {
            cli_mode = 1;
        } else if (strcmp(wa.host, "web.whatsapp.com") == 0 && i == 1) {
            wa.host = argv[i];
        } else if (atoi(argv[i]) > 0) {
            wa.port = (uint16_t)atoi(argv[i]);
        }
    }

    store_init();
    if (cli_mode) {
        wa_events_t ev = {.on_state = cli_on_state, .on_log = cli_on_log};
        wa_set_events(&ev);
        wa_worker(&wa);
        return 0;
    }
    wa_events_t ev = {
        .on_state = ui_gtk_set_state,
        .on_qr = ui_gtk_set_qr,
        .on_log = ui_gtk_log,
        .on_refresh = ui_gtk_refresh_chats,
    };
    wa_set_events(&ev);
    ui_gtk_set_send_cb(wa_on_ui_send);
    ui_gtk_set_lookup_cb(wa_on_ui_lookup);
    ui_gtk_set_pp_cb(wa_on_ui_pp);
    return ui_gtk_run(1, argv, wa_worker, &wa);
}
