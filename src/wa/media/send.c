#include "wa/internal.h"
#include "store/store.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void detect_media_meta(const char *path, int force_ptt, wa_media_type_t *type,
                              char *mime, size_t mcap) {
    if (force_ptt) { *type = WA_MEDIA_PTT; snprintf(mime, mcap, "audio/ogg; codecs=opus"); return; }
    const char *dot = strrchr(path, '.');
    char ext[16] = {0};
    if (dot) for (size_t i = 0; dot[i + 1] && i < 15; ++i) ext[i] = (char)tolower((unsigned char)dot[i + 1]);
    if (!strcmp(ext, "jpg") || !strcmp(ext, "jpeg")) { *type = WA_MEDIA_IMAGE; snprintf(mime, mcap, "image/jpeg"); }
    else if (!strcmp(ext, "png")) { *type = WA_MEDIA_IMAGE; snprintf(mime, mcap, "image/png"); }
    else if (!strcmp(ext, "webp")) { *type = WA_MEDIA_IMAGE; snprintf(mime, mcap, "image/webp"); }
    else if (!strcmp(ext, "gif")) { *type = WA_MEDIA_IMAGE; snprintf(mime, mcap, "image/gif"); }
    else if (!strcmp(ext, "mp3")) { *type = WA_MEDIA_AUDIO; snprintf(mime, mcap, "audio/mpeg"); }
    else if (!strcmp(ext, "ogg") || !strcmp(ext, "opus")) { *type = WA_MEDIA_AUDIO; snprintf(mime, mcap, "audio/ogg; codecs=opus"); }
    else if (!strcmp(ext, "wav")) { *type = WA_MEDIA_AUDIO; snprintf(mime, mcap, "audio/wav"); }
    else if (!strcmp(ext, "m4a")) { *type = WA_MEDIA_AUDIO; snprintf(mime, mcap, "audio/mp4"); }
    else if (!strcmp(ext, "mp4")) { *type = WA_MEDIA_VIDEO; snprintf(mime, mcap, "video/mp4"); }
    else if (!strcmp(ext, "webm")) { *type = WA_MEDIA_VIDEO; snprintf(mime, mcap, "video/webm"); }
    else if (!strcmp(ext, "pdf")) { *type = WA_MEDIA_DOCUMENT; snprintf(mime, mcap, "application/pdf"); }
    else { *type = WA_MEDIA_DOCUMENT; snprintf(mime, mcap, "application/octet-stream"); }
}

static uint8_t *read_file_all(const char *path, size_t *len_out) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long sz = ftell(f);
    if (sz <= 0 || sz > 16 * 1024 * 1024) { fclose(f); return NULL; }
    rewind(f); uint8_t *buf = malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) { free(buf); fclose(f); return NULL; }
    fclose(f); *len_out = (size_t)sz; return buf;
}

void wa_send_media_file(noise_ctx_t *noise, ws_tls_t *ws, const wa_session_t *sess,
                        const char *to_jid, wa_signal_session_t *sig,
                        const char *filepath, int force_ptt, const char *caption) {
    static const char *HKDF[] = {"WhatsApp Image Keys", "WhatsApp Document Keys",
                                 "WhatsApp Audio Keys", "WhatsApp Audio Keys", "WhatsApp Video Keys"};
    static const char *MTAG[] = {"image", "document", "audio", "ptt", "video"};
    static const char *LBL[]  = {"[Gambar]", "[Dokumen]", "[Audio]", "[Voice Note]", "[Video]"};

    size_t flen = 0;
    uint8_t *plain = read_file_all(filepath, &flen);
    if (!plain) { LOG_E("media", "failed to read file: %s", filepath); return; }

    wa_media_type_t mtype = WA_MEDIA_DOCUMENT;
    char mime[64], url[1024], dpath[512];
    detect_media_meta(filepath, force_ptt, &mtype, mime, sizeof(mime));

    wa_media_enc_t enc;
    if (signal_encrypt_media(plain, flen, HKDF[mtype], &enc) != 0) { free(plain); return; }
    free(plain);
    if (wa_media_upload(mtype, &enc, url, sizeof(url), dpath, sizeof(dpath)) != 0) {
        free(enc.enc_data); LOG_E("media", "upload failed"); return;
    }

    const char *base = strrchr(filepath, '/');
    base = base ? base + 1 : filepath;
    uint8_t *pt = NULL, *ct = NULL; size_t pt_len = 0, ct_len = 0; int is_pk = 0;
    int rc = signal_encode_media_msg(mtype, url, dpath, mime, base, caption, 3, &enc, &pt, &pt_len);
    free(enc.enc_data);
    if (rc != 0) { free(pt); return; }
    char msg_id[32], preview[256]; snprintf(msg_id, sizeof(msg_id), "3EB0%08X", wa_rand_u32());
    const char *wire_to = sig ? hist_pn_to_lid(to_jid) : NULL; if (!wire_to) wire_to = to_jid;
    wa_node_t *msg = wa_node_new("message");
    wa_node_set_attr(msg, "id", msg_id); wa_node_set_attr(msg, "to", wire_to); wa_node_set_attr(msg, "type", "media");
    if (!sig) {
        wa_sender_key_t sk;
        if ((session_load_sk(to_jid, "me", &sk) != 0 && signal_sk_keygen(&sk) != 0) || signal_sk_encrypt(&sk, pt, pt_len, &ct, &ct_len) != 0) { free(pt); wa_node_free(msg); return; }
        session_save_sk(to_jid, "me", &sk); free(pt);
        wa_node_t *en = wa_make_bin_node("enc", ct, ct_len); free(ct);
        wa_node_set_attr(en, "v", "2"); wa_node_set_attr(en, "type", "skmsg"); wa_node_set_attr(en, "mediatype", MTAG[mtype]);
        wa_node_add_child(msg, en);
    } else {
        if (signal_encrypt(sig, &sess->ident_kp, sess->reg_id, pt, pt_len, &ct, &ct_len, &is_pk) != 0) { free(pt); wa_node_free(msg); return; }
        session_save_sig(to_jid, sig);
        wa_node_t *parts = wa_node_new("participants"), *to_n = wa_node_new("to"), *en = wa_make_bin_node("enc", ct, ct_len); free(ct);
        wa_node_set_attr(to_n, "jid", wire_to); wa_node_set_attr(en, "v", "2"); wa_node_set_attr(en, "type", is_pk ? "pkmsg" : "msg"); wa_node_set_attr(en, "mediatype", MTAG[mtype]);
        wa_node_add_child(to_n, en); wa_node_add_child(parts, to_n); wa_md_append_fanout(parts, sess, to_jid, pt, pt_len); free(pt); wa_node_add_child(msg, parts);
        for (size_t i = 0; !is_pk && i < parts->child_count; ++i) { const char *et = wa_node_get_attr(wa_node_find_child(parts->children[i], "enc"), "type"); if (et && strcmp(et, "pkmsg") == 0) is_pk = 1; }
        if (is_pk) { uint8_t abuf[1024]; size_t alen = session_load_adv_acc(abuf, sizeof(abuf)); if (alen > 0) wa_node_add_child(msg, wa_make_bin_node("device-identity", abuf, alen)); }
    }
    wa_send_node(noise, ws, msg); wa_node_free(msg);

    if (mtype == WA_MEDIA_PTT) snprintf(preview, sizeof(preview), "%s", LBL[mtype]);
    else if (mtype == WA_MEDIA_DOCUMENT) {
        const char *dot = strrchr(base, '.'); char ext[12] = "FILE";
        if (dot && dot[1]) { size_t i = 0; for (; dot[i + 1] && i < 10; ++i) ext[i] = (char)toupper((unsigned char)dot[i + 1]); ext[i] = '\0'; }
        snprintf(preview, sizeof(preview), "[Dokumen] %s | %s · %zu kB", base, ext, (flen + 1023) / 1024);
    } else snprintf(preview, sizeof(preview), "%s %s", LBL[mtype], (caption && caption[0]) ? caption : base);
    store_add_message_ex(to_jid, msg_id, 1, 0, WA_STATUS_PENDING, preview);
    store_set_msg_extra(msg_id, filepath, NULL);
    wa_emit_refresh();
}
