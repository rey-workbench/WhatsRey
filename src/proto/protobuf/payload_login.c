#include "pb.h"
#include "config/app.h"

uint32_t g_wa_ver_tertiary = WA_VER_TERTIARY;

int pb_build_ua_webinfo(pb_buf_t *ua, pb_buf_t *webinfo) {
    pb_buf_t appver;
    pb_buf_init(&appver);
    int rc = 0;
    rc |= pb_write_u32(&appver, 1, WA_VER_PRIMARY);
    rc |= pb_write_u32(&appver, 2, WA_VER_SECONDARY);
    rc |= pb_write_u32(&appver, 3, g_wa_ver_tertiary);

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

int pb_encode_client_payload_login(uint64_t username, uint32_t device, pb_buf_t *out) {
    pb_buf_t ua, webinfo;
    pb_buf_init(&ua);
    pb_buf_init(&webinfo);
    int rc = pb_build_ua_webinfo(&ua, &webinfo);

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
