#include "internal.h"
#include "proto/protobuf/pb.h"
#include <openssl/crypto.h>
#include <stdlib.h>

int noise_handshake(noise_ctx_t *ctx, ws_tls_t *ws,
                    const noise_keypair_t *static_kp,
                    const uint8_t *client_payload, size_t payload_len) {
    noise_init(ctx);
    noise_keypair_t eph;
    if (noise_x25519_keygen(&eph) != 0) return -1;
    noise_authenticate(ctx, eph.pub, 32);

    pb_buf_t hello;
    pb_buf_init(&hello);
    if (pb_encode_client_hello(eph.pub, &hello) != 0) { pb_buf_free(&hello); return -1; }
    int rc = noise_send_wa_frame(ws, 1, hello.data, hello.len);
    pb_buf_free(&hello);
    if (rc != 0) return -1;

    uint8_t *srv_raw = NULL;
    size_t srv_len = 0;
    if (noise_recv_wa_frame(ctx, ws, &srv_raw, &srv_len) != 0) return -1;

    wa_server_hello_t sh;
    if (pb_decode_server_hello(srv_raw, srv_len, &sh) != 0) { free(srv_raw); return -1; }
    free(srv_raw);

    noise_authenticate(ctx, sh.ephemeral, 32);
    uint8_t shared[32];
    if (noise_x25519_dh(eph.priv, sh.ephemeral, shared) != 0 ||
        noise_mix_key(ctx, shared, 32) != 0) { wa_server_hello_free(&sh); return -1; }

    uint8_t *srv_stat = sh.static_len >= 16 ? malloc(sh.static_len) : NULL;
    uint8_t *srv_cert = sh.payload_len >= 16 ? malloc(sh.payload_len) : NULL;
    if (!srv_stat || !srv_cert ||
        noise_decrypt_and_hash(ctx, sh.static_enc, sh.static_len, srv_stat) != 0 ||
        noise_x25519_dh(eph.priv, srv_stat, shared) != 0 ||
        noise_mix_key(ctx, shared, 32) != 0 ||
        noise_decrypt_and_hash(ctx, sh.payload_enc, sh.payload_len, srv_cert) != 0) {
        free(srv_stat); free(srv_cert); wa_server_hello_free(&sh);
        OPENSSL_cleanse(&eph, sizeof(eph)); OPENSSL_cleanse(shared, sizeof(shared));
        return -1;
    }
    free(srv_stat); free(srv_cert);
    OPENSSL_cleanse(&eph, sizeof(eph));

    uint8_t stat_enc[48];
    if (noise_encrypt_and_hash(ctx, static_kp->pub, 32, stat_enc) != 0 ||
        noise_x25519_dh(static_kp->priv, sh.ephemeral, shared) != 0 ||
        noise_mix_key(ctx, shared, 32) != 0) { wa_server_hello_free(&sh); OPENSSL_cleanse(shared, sizeof(shared)); return -1; }
    OPENSSL_cleanse(shared, sizeof(shared));
    wa_server_hello_free(&sh);

    uint8_t *pay_enc = malloc(payload_len + 16);
    if (!pay_enc) return -1;
    if (noise_encrypt_and_hash(ctx, client_payload, payload_len, pay_enc) != 0) {
        free(pay_enc);
        return -1;
    }

    pb_buf_t fin;
    pb_buf_init(&fin);
    rc = pb_encode_client_finish(stat_enc, sizeof(stat_enc), pay_enc, payload_len + 16, &fin);
    free(pay_enc);
    if (rc != 0) { pb_buf_free(&fin); return -1; }

    rc = noise_send_wa_frame(ws, 0, fin.data, fin.len);
    pb_buf_free(&fin);
    return (rc == 0) ? noise_finish_init(ctx) : -1;
}
