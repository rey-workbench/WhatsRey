#include "wa/internal.h"
#include "store/store.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char msg_id[64]; wa_media_desc_t desc; } media_dl_job_t;

static void *media_dl_worker(void *arg) {
    static const char *HKDF[] = {"WhatsApp Image Keys", "WhatsApp Document Keys",
                                 "WhatsApp Audio Keys", "WhatsApp Audio Keys", "WhatsApp Video Keys"};
    static const char *EXTS[] = {".jpg", ".bin", ".ogg", ".ogg", ".mp4"};
    media_dl_job_t *job = arg;
    uint8_t *enc = NULL, *dec = NULL;
    size_t elen = 0, dlen = 0;
    if (tls_http_get("mmg.whatsapp.net", 443, job->desc.direct_path, &enc, &elen) == 0 && elen > 10) {
        int t = (job->desc.type >= 0 && job->desc.type <= 4) ? job->desc.type : 1;
        if (signal_decrypt_media(enc, elen, job->desc.media_key, HKDF[t], &dec, &dlen) == 0 && dlen > 0) {
            char path[576];
            const char *ext = (t == WA_MEDIA_DOCUMENT && strrchr(job->desc.filename, '.'))
                              ? strrchr(job->desc.filename, '.') : EXTS[t];
            store_jid_path("media_", job->msg_id, ext, path, sizeof(path));
            if (store_write_atomic(path, dec, dlen) == 0) {
                store_set_msg_extra(job->msg_id, path, NULL);
                LOG_I("media", "saved %s (%zuB)", path, dlen);
                wa_emit_refresh();
            }
            free(dec);
        } else {
            LOG_W("media", "decrypt failed (id=%s, len=%zu)", job->msg_id, elen);
        }
        free(enc);
    } else {
        LOG_W("media", "dl failed (id=%s, path=%.64s)", job->msg_id, job->desc.direct_path);
    }
    free(job);
    return NULL;
}

void wa_download_media_async(const char *msg_id, const wa_media_desc_t *desc) {
    if (!msg_id || !msg_id[0] || !desc || !desc->has_key || !desc->direct_path[0]) return;
    media_dl_job_t *job = calloc(1, sizeof(*job));
    if (!job) return;
    snprintf(job->msg_id, sizeof(job->msg_id), "%s", msg_id);
    job->desc = *desc;
    pthread_t th;
    if (pthread_create(&th, NULL, media_dl_worker, job) == 0) pthread_detach(th);
    else free(job);
}
