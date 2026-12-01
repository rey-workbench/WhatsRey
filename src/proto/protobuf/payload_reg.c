#include "pb.h"
#include "config/app.h"

#include <openssl/evp.h>
#include <stdio.h>
#include <string.h>

int pb_build_ua_webinfo(pb_buf_t *ua, pb_buf_t *webinfo);

int pb_encode_client_payload_reg(const wa_reg_data_t *reg, pb_buf_t *out) {
    pb_buf_t ua, webinfo, devprops, devver, hsc, pairing;
    pb_buf_init(&ua); pb_buf_init(&webinfo); pb_buf_init(&devprops);
    pb_buf_init(&devver); pb_buf_init(&hsc); pb_buf_init(&pairing);

    int rc = pb_build_ua_webinfo(&ua, &webinfo);
    rc |= pb_write_u32(&devver, 1, 10);
    rc |= pb_write_u32(&devver, 2, 15);
    rc |= pb_write_u32(&devver, 3, 7);

    rc |= pb_write_u32(&hsc, 3, 10240);
    rc |= pb_write_bool(&hsc, 4, 1);
    rc |= pb_write_bool(&hsc, 6, 0);
    rc |= pb_write_bool(&hsc, 7, 1);
    rc |= pb_write_bool(&hsc, 8, 1);
    rc |= pb_write_bool(&hsc, 9, 1);
    rc |= pb_write_bool(&hsc, 10, 1);
    rc |= pb_write_bool(&hsc, 11, 1);
    rc |= pb_write_bool(&hsc, 12, 1);
    rc |= pb_write_bool(&hsc, 14, 1);
    rc |= pb_write_bool(&hsc, 15, 0);

    rc |= pb_write_string(&devprops, 1, "Ubuntu");
    rc |= pb_write_bytes(&devprops, 2, devver.data, devver.len);
    rc |= pb_write_u32(&devprops, 3, 1);
    rc |= pb_write_bool(&devprops, 4, 0);
    rc |= pb_write_bytes(&devprops, 5, hsc.data, hsc.len);

    uint8_t reg_id_be[4], skey_id_be[3], keytype = 0x05, build_hash[16] = {0};
    pb_write_be32(reg_id_be, reg->reg_id);
    pb_write_be24(skey_id_be, reg->skey_id);
    char ver_str[32];
    snprintf(ver_str, sizeof(ver_str), "%u.%u.%u",
             WA_VER_PRIMARY, WA_VER_SECONDARY, g_wa_ver_tertiary);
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

    rc |= pb_write_bool(out, 3, 0);
    rc |= pb_write_bytes(out, 5, ua.data, ua.len);
    rc |= pb_write_bytes(out, 6, webinfo.data, webinfo.len);
    rc |= pb_write_u32(out, 12, 1);
    rc |= pb_write_u32(out, 13, 1);
    rc |= pb_write_bytes(out, 19, pairing.data, pairing.len);
    rc |= pb_write_bool(out, 33, 0);

    pb_buf_free(&ua); pb_buf_free(&webinfo); pb_buf_free(&devprops);
    pb_buf_free(&devver); pb_buf_free(&hsc); pb_buf_free(&pairing);
    return rc ? -1 : 0;
}
