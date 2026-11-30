#include "pb.h"

#include <openssl/evp.h>
#include <stdlib.h>
#include <string.h>

void pb_buf_init(pb_buf_t *b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

void pb_buf_free(pb_buf_t *b) {
    free(b->data);
    b->data = NULL;
    b->len = b->cap = 0;
}

int pb_buf_append(pb_buf_t *b, const uint8_t *src, size_t len) {
    if (len == 0) return 0;
    if (b->len + len > b->cap) {
        size_t ncap = b->cap ? b->cap * 2 : 128;
        while (ncap < b->len + len) ncap *= 2;
        uint8_t *tmp = realloc(b->data, ncap);
        if (!tmp) return -1;
        b->data = tmp;
        b->cap = ncap;
    }
    memcpy(b->data + b->len, src, len);
    b->len += len;
    return 0;
}

int pb_write_varint(pb_buf_t *b, uint64_t v) {
    uint8_t tmp[10];
    size_t n = 0;
    do {
        uint8_t byte = (uint8_t)(v & 0x7F);
        v >>= 7;
        if (v) byte |= 0x80;
        tmp[n++] = byte;
    } while (v);
    return pb_buf_append(b, tmp, n);
}

int pb_write_tag(pb_buf_t *b, uint32_t field, uint8_t wire_type) {
    return pb_write_varint(b, ((uint64_t)field << 3) | (wire_type & 7));
}

int pb_write_u32(pb_buf_t *b, uint32_t field, uint32_t v) {
    if (pb_write_tag(b, field, 0) != 0) return -1;
    return pb_write_varint(b, v);
}

int pb_write_bool(pb_buf_t *b, uint32_t field, int v) {
    return pb_write_u32(b, field, v ? 1 : 0);
}

int pb_write_bytes(pb_buf_t *b, uint32_t field, const uint8_t *data, size_t len) {
    if (pb_write_tag(b, field, 2) != 0) return -1;
    if (pb_write_varint(b, len) != 0) return -1;
    return pb_buf_append(b, data, len);
}

int pb_write_string(pb_buf_t *b, uint32_t field, const char *s) {
    return pb_write_bytes(b, field, (const uint8_t *)s, strlen(s));
}

int pb_read_varint(const uint8_t *buf, size_t len, size_t *pos, uint64_t *out) {
    uint64_t res = 0;
    int shift = 0;
    while (*pos < len && shift <= 63) {
        uint8_t byte = buf[(*pos)++];
        res |= (uint64_t)(byte & 0x7F) << shift;
        if (!(byte & 0x80)) {
            *out = res;
            return 0;
        }
        shift += 7;
    }
    return -1;
}

static int pb_skip_field(const uint8_t *buf, size_t len, size_t *pos, uint8_t wire) {
    uint64_t v = 0;
    switch (wire) {
        case 0: return pb_read_varint(buf, len, pos, &v);
        case 1: if (*pos + 8 > len) return -1; *pos += 8; return 0;
        case 2:
            if (pb_read_varint(buf, len, pos, &v) != 0 || *pos + v > len) return -1;
            *pos += (size_t)v;
            return 0;
        case 5: if (*pos + 4 > len) return -1; *pos += 4; return 0;
        default: return -1;
    }
}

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

static void write_be32(uint8_t out[4], uint32_t v) {
    out[0] = (uint8_t)((v >> 24) & 0xFF);
    out[1] = (uint8_t)((v >> 16) & 0xFF);
    out[2] = (uint8_t)((v >> 8) & 0xFF);
    out[3] = (uint8_t)(v & 0xFF);
}

static void write_be24(uint8_t out[3], uint32_t v) {
    out[0] = (uint8_t)((v >> 16) & 0xFF);
    out[1] = (uint8_t)((v >> 8) & 0xFF);
    out[2] = (uint8_t)(v & 0xFF);
}

static int build_ua_webinfo(pb_buf_t *ua, pb_buf_t *webinfo) {
    pb_buf_t appver;
    pb_buf_init(&appver);
    int rc = 0;
    /* AppVersion: 2.3000.1043857760 */
    rc |= pb_write_u32(&appver, 1, 2);
    rc |= pb_write_u32(&appver, 2, 3000);
    rc |= pb_write_u32(&appver, 3, 1043857760);

    rc |= pb_write_u32(ua, 1, 14); /* WEB */
    rc |= pb_write_bytes(ua, 2, appver.data, appver.len);
    rc |= pb_write_string(ua, 3, "000");
    rc |= pb_write_string(ua, 4, "000");
    rc |= pb_write_string(ua, 5, "0.1");
    rc |= pb_write_string(ua, 7, "Desktop");
    rc |= pb_write_string(ua, 8, "0.1");
    rc |= pb_write_u32(ua, 10, 0); /* RELEASE */
    rc |= pb_write_string(ua, 11, "en");
    rc |= pb_write_string(ua, 12, "US");

    rc |= pb_write_u32(webinfo, 4, 0); /* WEB_BROWSER */
    pb_buf_free(&appver);
    return rc ? -1 : 0;
}

int pb_encode_client_payload_reg(const wa_reg_data_t *reg, pb_buf_t *out) {
    pb_buf_t ua, webinfo, devprops, devver, hsc, pairing;
    pb_buf_init(&ua);
    pb_buf_init(&webinfo);
    pb_buf_init(&devprops);
    pb_buf_init(&devver);
    pb_buf_init(&hsc);
    pb_buf_init(&pairing);

    int rc = build_ua_webinfo(&ua, &webinfo);

    /* DeviceProps.version: 10.15.7 */
    rc |= pb_write_u32(&devver, 1, 10);
    rc |= pb_write_u32(&devver, 2, 15);
    rc |= pb_write_u32(&devver, 3, 7);

    /* HistorySyncConfig (exact WAProto field numbers) */
    rc |= pb_write_u32(&hsc, 3, 10240); /* storageQuotaMb */
    rc |= pb_write_bool(&hsc, 4, 1);    /* inlineInitialPayloadInE2EeMsg */
    rc |= pb_write_bool(&hsc, 6, 0);    /* supportCallLogHistory */
    rc |= pb_write_bool(&hsc, 7, 1);    /* supportBotUserAgentChatHistory */
    rc |= pb_write_bool(&hsc, 8, 1);    /* supportCagReactionsAndPolls */
    rc |= pb_write_bool(&hsc, 9, 1);    /* supportBizHostedMsg */
    rc |= pb_write_bool(&hsc, 10, 1);   /* supportRecentSyncChunkMessageCountTuning */
    rc |= pb_write_bool(&hsc, 11, 1);   /* supportHostedGroupMsg */
    rc |= pb_write_bool(&hsc, 12, 1);   /* supportFbidBotChatHistory */
    rc |= pb_write_bool(&hsc, 14, 1);   /* supportMessageAssociation */
    rc |= pb_write_bool(&hsc, 15, 0);   /* supportGroupHistory */

    /* DeviceProps: os="Ubuntu", version, platformType=1 (CHROME), requireFullSync=false, historySyncConfig */
    rc |= pb_write_string(&devprops, 1, "Ubuntu");
    rc |= pb_write_bytes(&devprops, 2, devver.data, devver.len);
    rc |= pb_write_u32(&devprops, 3, 1);
    rc |= pb_write_bool(&devprops, 4, 0);
    rc |= pb_write_bytes(&devprops, 5, hsc.data, hsc.len);

    /* DevicePairingData */
    uint8_t reg_id_be[4], skey_id_be[3];
    write_be32(reg_id_be, reg->reg_id);
    write_be24(skey_id_be, reg->skey_id);
    uint8_t keytype = 0x05;
    uint8_t build_hash[16] = {0};
    const char *ver_str = "2.3000.1043857760";
    unsigned int md_len = 0;
    EVP_Digest(ver_str, strlen(ver_str), build_hash, &md_len, EVP_md5(), NULL);

    rc |= pb_write_bytes(&pairing, 1, reg_id_be, 4);
    rc |= pb_write_bytes(&pairing, 2, &keytype, 1);
    rc |= pb_write_bytes(&pairing, 3, reg->identity_pub, 32);
    rc |= pb_write_bytes(&pairing, 4, skey_id_be, 3);
    rc |= pb_write_bytes(&pairing, 5, reg->skey_pub, 32);
    rc |= pb_write_bytes(&pairing, 6, reg->skey_sig, 64);
    rc |= pb_write_bytes(&pairing, 7, build_hash, sizeof(build_hash));
    rc |= pb_write_bytes(&pairing, 8, devprops.data, devprops.len);

    /* ClientPayload */
    rc |= pb_write_bool(out, 3, 0); /* passive = false */
    rc |= pb_write_bytes(out, 5, ua.data, ua.len);
    rc |= pb_write_bytes(out, 6, webinfo.data, webinfo.len);
    rc |= pb_write_u32(out, 12, 1); /* connectType = WIFI_UNKNOWN */
    rc |= pb_write_u32(out, 13, 1); /* connectReason = USER_ACTIVATED */
    rc |= pb_write_bytes(out, 19, pairing.data, pairing.len);
    rc |= pb_write_bool(out, 33, 0); /* pull = false */

    pb_buf_free(&ua);
    pb_buf_free(&webinfo);
    pb_buf_free(&devprops);
    pb_buf_free(&devver);
    pb_buf_free(&hsc);
    pb_buf_free(&pairing);
    return rc ? -1 : 0;
}

int pb_encode_client_payload_login(uint64_t username, uint32_t device, pb_buf_t *out) {
    pb_buf_t ua, webinfo;
    pb_buf_init(&ua);
    pb_buf_init(&webinfo);
    int rc = build_ua_webinfo(&ua, &webinfo);

    rc |= pb_write_tag(out, 1, 0);
    rc |= pb_write_varint(out, username);
    rc |= pb_write_bool(out, 3, 1); /* passive = true */
    rc |= pb_write_bytes(out, 5, ua.data, ua.len);
    rc |= pb_write_bytes(out, 6, webinfo.data, webinfo.len);
    rc |= pb_write_u32(out, 12, 1); /* connectType = WIFI_UNKNOWN */
    rc |= pb_write_u32(out, 13, 1); /* connectReason = USER_ACTIVATED */
    rc |= pb_write_u32(out, 18, device);
    rc |= pb_write_bool(out, 33, 1); /* pull = true */
    rc |= pb_write_bool(out, 41, 0); /* lidDbMigrated = false */

    pb_buf_free(&ua);
    pb_buf_free(&webinfo);
    return rc ? -1 : 0;
}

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
        } else {
            if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
        }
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
        } else {
            if (pb_skip_field(buf, len, &pos, wire) != 0) return -1;
        }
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
