#include "pb.h"

#include <string.h>

int pb_decode_adv_hmac(const uint8_t *buf, size_t len, wa_adv_hmac_t *out) {
    memset(out, 0, sizeof(*out));
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            if (field == 1) { out->details = buf + pos; out->details_len = (size_t)blen; }
            else if (field == 2) { out->hmac = buf + pos; out->hmac_len = (size_t)blen; }
            pos += (size_t)blen;
        } else if (wire == 0 && field == 3) {
            uint64_t v = 0;
            if (pb_read_varint(buf, len, &pos, &v) != 0) return -1;
            out->account_type = (uint32_t)v;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
    }
    return (out->details && out->hmac) ? 0 : -1;
}

int pb_decode_adv_signed(const uint8_t *buf, size_t len, wa_adv_signed_t *out) {
    memset(out, 0, sizeof(*out));
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 2) {
            uint64_t blen = 0;
            if (pb_read_varint(buf, len, &pos, &blen) != 0 || pos + blen > len) return -1;
            if (field == 1) { out->details = buf + pos; out->details_len = (size_t)blen; }
            else if (field == 2) { out->account_sig_key = buf + pos; out->account_sig_key_len = (size_t)blen; }
            else if (field == 3) { out->account_sig = buf + pos; out->account_sig_len = (size_t)blen; }
            pos += (size_t)blen;
        } else if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
    }
    return (out->details && out->account_sig_key && out->account_sig) ? 0 : -1;
}

int pb_decode_adv_key_index(const uint8_t *buf, size_t len, uint32_t *key_index_out) {
    *key_index_out = 0;
    size_t pos = 0;
    while (pos < len) {
        uint64_t tag = 0;
        if (pb_read_varint(buf, len, &pos, &tag) != 0) return -1;
        uint32_t field = (uint32_t)(tag >> 3);
        uint8_t wire = (uint8_t)(tag & 7);
        if (wire == 0 && field == 3) {
            uint64_t v = 0;
            if (pb_read_varint(buf, len, &pos, &v) != 0) return -1;
            *key_index_out = (uint32_t)v;
            return 0;
        }
        if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
    }
    return 0;
}

int pb_encode_adv_signed_reply(const wa_adv_signed_t *in, const uint8_t device_sig[64], pb_buf_t *out) {
    int rc = 0;
    rc |= pb_write_bytes(out, 1, in->details, in->details_len);
    rc |= pb_write_bytes(out, 3, in->account_sig, in->account_sig_len);
    rc |= pb_write_bytes(out, 4, device_sig, 64);
    return rc ? -1 : 0;
}
