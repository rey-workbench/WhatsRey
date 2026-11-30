#include "pb.h"

#include <stdlib.h>
#include <string.h>

int pb_encode_client_hello(const uint8_t eph[32], pb_buf_t *out) {
    pb_buf_t inner;
    pb_buf_init(&inner);
    if (pb_write_bytes(&inner, 1, eph, 32) != 0) { pb_buf_free(&inner); return -1; }
    int rc = pb_write_bytes(out, 2, inner.data, inner.len);
    pb_buf_free(&inner);
    return rc;
}

int pb_encode_client_finish(const uint8_t *stat, size_t stat_len,
                            const uint8_t *payload, size_t payload_len,
                            pb_buf_t *out) {
    pb_buf_t inner;
    pb_buf_init(&inner);
    if (pb_write_bytes(&inner, 1, stat, stat_len) != 0 ||
        pb_write_bytes(&inner, 2, payload, payload_len) != 0) {
        pb_buf_free(&inner);
        return -1;
    }
    int rc = pb_write_bytes(out, 4, inner.data, inner.len);
    pb_buf_free(&inner);
    return rc;
}

static int parse_server_hello_inner(const uint8_t *buf, size_t len, wa_server_hello_t *out) {
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire != 2) {
            if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
            continue;
        }
        uint64_t blen = 0;
        if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
        const uint8_t *ptr = buf + pos;
        pos += (size_t)blen;
        if (field == 1 && blen <= sizeof(out->ephemeral)) {
            memcpy(out->ephemeral, ptr, (size_t)blen);
            out->ephemeral_len = (size_t)blen;
        } else if (field == 2) {
            out->static_enc = malloc((size_t)blen);
            if (!out->static_enc) return -1;
            memcpy(out->static_enc, ptr, (size_t)blen);
            out->static_len = (size_t)blen;
        } else if (field == 3) {
            out->payload_enc = malloc((size_t)blen);
            if (!out->payload_enc) return -1;
            memcpy(out->payload_enc, ptr, (size_t)blen);
            out->payload_len = (size_t)blen;
        }
    }
    return (out->ephemeral_len == 32 && out->static_enc && out->payload_enc) ? 0 : -1;
}

int pb_decode_server_hello(const uint8_t *buf, size_t len, wa_server_hello_t *out) {
    memset(out, 0, sizeof(*out));
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) goto fail;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (field == 3 && wire == 2) {
            uint64_t slen = 0;
            if (pb_read_varint(buf, len, &pos, &slen) != 0 || pos + slen > len) goto fail;
            if (parse_server_hello_inner(buf + pos, (size_t)slen, out) != 0) goto fail;
            return 0;
        }
        if (pb_skip_field(buf, len, &pos, wire) != 0) goto fail;
    }
fail:
    wa_server_hello_free(out);
    return -1;
}

void wa_server_hello_free(wa_server_hello_t *sh) {
    free(sh->static_enc);
    free(sh->payload_enc);
    memset(sh, 0, sizeof(*sh));
}
