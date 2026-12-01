#include "signal.h"
#include "proto/protobuf/pb.h"

#include <time.h>

static int write_u64(pb_buf_t *b, uint32_t field, uint64_t v) {
    if (pb_write_tag(b, field, 0) != 0) return -1;
    return pb_write_varint(b, v);
}

int signal_encode_media_msg(wa_media_type_t type, const char *url, const char *direct_path,
                            const char *mimetype, const char *filename, const char *caption,
                            uint32_t seconds, const wa_media_enc_t *enc,
                            uint8_t **out, size_t *out_len) {
    pb_buf_t inner, msg;
    pb_buf_init(&inner); pb_buf_init(&msg);
    int rc = 0;
    uint64_t ts = (uint64_t)time(NULL);
    uint32_t outer_field = 7;

    rc |= pb_write_string(&inner, 1, url);
    rc |= pb_write_string(&inner, 2, mimetype);
    if (type == WA_MEDIA_IMAGE) {
        outer_field = 3;
        if (caption && caption[0]) rc |= pb_write_string(&inner, 3, caption);
        rc |= pb_write_bytes(&inner, 4, enc->file_sha256, 32);
        rc |= write_u64(&inner, 5, enc->plain_len);
        if (enc->height) rc |= pb_write_u32(&inner, 6, enc->height);
        if (enc->width) rc |= pb_write_u32(&inner, 7, enc->width);
        rc |= pb_write_bytes(&inner, 8, enc->media_key, 32);
        rc |= pb_write_bytes(&inner, 9, enc->file_enc_sha256, 32);
        rc |= pb_write_string(&inner, 11, direct_path);
        rc |= write_u64(&inner, 12, ts);
    } else if (type == WA_MEDIA_AUDIO || type == WA_MEDIA_PTT) {
        outer_field = 8;
        rc |= pb_write_bytes(&inner, 3, enc->file_sha256, 32);
        rc |= write_u64(&inner, 4, enc->plain_len);
        rc |= pb_write_u32(&inner, 5, seconds ? seconds : 1);
        rc |= pb_write_bool(&inner, 6, type == WA_MEDIA_PTT);
        rc |= pb_write_bytes(&inner, 7, enc->media_key, 32);
        rc |= pb_write_bytes(&inner, 8, enc->file_enc_sha256, 32);
        rc |= pb_write_string(&inner, 9, direct_path);
        rc |= write_u64(&inner, 10, ts);
    } else if (type == WA_MEDIA_VIDEO) {
        outer_field = 9;
        rc |= pb_write_bytes(&inner, 3, enc->file_sha256, 32);
        rc |= write_u64(&inner, 4, enc->plain_len);
        rc |= pb_write_bytes(&inner, 6, enc->media_key, 32);
        if (caption && caption[0]) rc |= pb_write_string(&inner, 7, caption);
        rc |= pb_write_bytes(&inner, 11, enc->file_enc_sha256, 32);
        rc |= pb_write_string(&inner, 13, direct_path);
        rc |= write_u64(&inner, 14, ts);
    } else {
        outer_field = 7;
        const char *fn = (filename && filename[0]) ? filename : "file";
        rc |= pb_write_string(&inner, 3, fn);
        rc |= pb_write_bytes(&inner, 4, enc->file_sha256, 32);
        rc |= write_u64(&inner, 5, enc->plain_len);
        rc |= pb_write_bytes(&inner, 7, enc->media_key, 32);
        rc |= pb_write_string(&inner, 8, fn);
        rc |= pb_write_bytes(&inner, 9, enc->file_enc_sha256, 32);
        rc |= pb_write_string(&inner, 10, direct_path);
        rc |= write_u64(&inner, 11, ts);
    }

    uint8_t pad = 0x01;
    rc |= pb_write_bytes(&msg, outer_field, inner.data, inner.len);
    rc |= pb_buf_append(&msg, &pad, 1);
    pb_buf_free(&inner);
    if (rc != 0) { pb_buf_free(&msg); return -1; }
    *out = msg.data; *out_len = msg.len;
    return 0;
}
