#include "wa/internal.h"
#include "config/app.h"
#include "proto/protobuf/pb.h"
#include "store/store.h"

#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int build_handshake_payload(const wa_session_t *sess, int has_session, pb_buf_t *payload) {
    pb_buf_init(payload);
    if (has_session) return pb_encode_client_payload_login(sess->username, sess->device, payload);
    wa_reg_data_t reg = {.reg_id = sess->reg_id, .skey_id = sess->skey_id};
    memcpy(reg.identity_pub, sess->ident_kp.pub, 32);
    memcpy(reg.skey_pub, sess->skey_kp.pub, 32);
    uint8_t skey_msg[33] = {0x05};
    memcpy(skey_msg + 1, sess->skey_kp.pub, 32);
    if (noise_xeddsa_sign(sess->ident_kp.priv, skey_msg, sizeof(skey_msg), reg.skey_sig) != 0) return -1;
    return pb_encode_client_payload_reg(&reg, payload);
}

static int init_new_session(wa_session_t *sess) {
    store_clear();
    wa_emit_refresh();
    sess->magic = WA_SESSION_MAGIC;
    sess->version = 1;
    if (noise_x25519_keygen(&sess->noise_kp) != 0 ||
        noise_x25519_keygen(&sess->ident_kp) != 0 ||
        noise_x25519_keygen(&sess->skey_kp) != 0 ||
        RAND_bytes(sess->adv_secret, sizeof(sess->adv_secret)) != 1) {
        wa_emit_state("ERROR", "keygen failed");
        return -1;
    }
    sess->reg_id = (wa_rand_u32() % 16380) + 1;
    sess->skey_id = (wa_rand_u32() & 0xFFFFFF) | 1;
    return 0;
}

void *wa_worker(void *arg) {
    wa_args_t *wa = arg;
    int backoff = 1, fail_streak = 0;
    uint32_t v = tls_http_fetch_wa_ver(wa->host, wa->port);
    if (v) g_wa_ver_tertiary = v;
    for (;;) {
        wa_emit_state("CONNECTING", "");
        wa_session_t sess = {0};
        int has_session = (session_load(&sess) == 0 && sess.username != 0);
        if (!has_session) {
            if (init_new_session(&sess) != 0) return NULL;
        } else {
            LOG_I("wa", "loaded %s (user=%llu, dev=%u)", WA_SESSION_FILE,
                  (unsigned long long)sess.username, sess.device);
        }

        pb_buf_t payload;
        if (build_handshake_payload(&sess, has_session, &payload) != 0) {
            pb_buf_free(&payload);
            OPENSSL_cleanse(&sess, sizeof(sess));
            return NULL;
        }

        ws_tls_t ws;
        if (ws_tls_connect(&ws, wa->host, wa->port, wa->path) != 0) {
            pb_buf_free(&payload);
            OPENSSL_cleanse(&sess, sizeof(sess));
            wa_emit_state("DISCONNECTED", "ws_tls_connect failed, retrying");
            sleep((unsigned int)backoff);
            backoff = backoff < 32 ? backoff * 2 : 32;
            continue;
        }

        noise_ctx_t noise;
        if (noise_handshake(&noise, &ws, &sess.noise_kp, payload.data, payload.len) != 0) {
            pb_buf_free(&payload); noise_free(&noise); ws_tls_close(&ws);
            OPENSSL_cleanse(&sess, sizeof(sess));
            wa_emit_state("DISCONNECTED", "noise_handshake failed, retrying");
            sleep((unsigned int)backoff);
            backoff = backoff < 32 ? backoff * 2 : 32;
            continue;
        }
        pb_buf_free(&payload);
        if (has_session) wa_emit_state("AUTHENTICATING", "");
        time_t conn_t = time(NULL);
        int act = wa_run_event_loop(&noise, &ws, &sess);
        noise_free(&noise); ws_tls_close(&ws); OPENSSL_cleanse(&sess, sizeof(sess));
        if (act == 1) { fail_streak = 0; backoff = 1; sleep(1); continue; }
        if (act == 2) {
            if (++fail_streak >= 5) { wa_emit_state("ERROR", "connection rejected"); return NULL; }
            if ((v = tls_http_fetch_wa_ver(wa->host, wa->port))) g_wa_ver_tertiary = v;
        } else {
            fail_streak = 0;
            if (time(NULL) - conn_t >= 30) backoff = 1;
        }
        sleep((unsigned int)backoff);
        backoff = backoff < 32 ? backoff * 2 : 32;
    }
    return NULL;
}
