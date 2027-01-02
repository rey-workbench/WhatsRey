#include "wa/internal.h"
#include "store/store.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#define MAX_MEDIA_DL 2
#define DL_QUEUE_CAP 32
typedef struct { char msg_id[64]; wa_media_desc_t desc; } media_dl_job_t;
static pthread_mutex_t g_dl_mu = PTHREAD_MUTEX_INITIALIZER;
static media_dl_job_t g_dl_q[DL_QUEUE_CAP];
static size_t g_dl_head = 0, g_dl_cnt = 0;
static int g_dl_active = 0;

static void run_dl_job(const media_dl_job_t *job) {
    static const char *HKDF[] = {"WhatsApp Image Keys", "WhatsApp Document Keys",
                                 "WhatsApp Audio Keys", "WhatsApp Audio Keys", "WhatsApp Video Keys",
                                 "WhatsApp Image Keys", "WhatsApp Video Keys"};
    static const char *EXTS[] = {".jpg", ".bin", ".ogg", ".ogg", ".mp4", ".webp", ".mp4"};
    uint8_t *enc = NULL, *dec = NULL; size_t elen = 0, dlen = 0;
    if (tls_http_get(WA_MMG_HOST, 443, job->desc.direct_path, &enc, &elen) == 0 && elen > 10) {
        int t = (job->desc.type >= 0 && job->desc.type <= 6) ? job->desc.type : 1;
        int ok = signal_decrypt_media(enc, elen, job->desc.media_key, HKDF[t], &dec, &dlen);
        free(enc);
        if (ok == 0 && dlen > 0) {
            char path[576];
            const char *ext = (t == WA_MEDIA_DOCUMENT && strrchr(job->desc.filename, '.'))
                              ? strrchr(job->desc.filename, '.') : EXTS[t];
            store_jid_path("media_", job->msg_id, ext, path, sizeof(path));
            if (store_write_atomic(path, dec, dlen) == 0) {
#ifndef _WIN32
                if (t == WA_MEDIA_STICKER) {
                    char png[576]; store_jid_path("media_", job->msg_id, ".png", png, sizeof(png));
                    pid_t p = fork();
                    if (p == 0) {
                        int dn = open("/dev/null", O_RDWR);
                        if (dn >= 0) { dup2(dn, 0); dup2(dn, 1); dup2(dn, 2); close(dn); }
                        execlp("ffmpeg", "ffmpeg", "-y", "-nostdin", "-loglevel", "quiet", "-i", path, "-frames:v", "1", png, (char *)NULL);
                        _exit(127);
                    }
                    if (p > 0 && waitpid(p, NULL, 0) > 0 && access(png, R_OK) == 0) snprintf(path, sizeof(path), "%s", png);
                }
#endif
                store_set_msg_extra(job->msg_id, path, NULL);
                LOG_I("media", "saved %s (%zuB)", path, dlen);
                wa_emit_refresh();
            }
            free(dec);
        } else LOG_W("media", "decrypt failed (id=%s, len=%zu)", job->msg_id, elen);
    } else LOG_W("media", "dl failed (id=%s, path=%.64s)", job->msg_id, job->desc.direct_path);
}

static void *media_dl_worker(void *arg) {
    (void)arg;
    for (;;) {
        media_dl_job_t job;
        pthread_mutex_lock(&g_dl_mu);
        if (g_dl_cnt == 0) { g_dl_active--; pthread_mutex_unlock(&g_dl_mu); return NULL; }
        job = g_dl_q[g_dl_head]; g_dl_head = (g_dl_head + 1) % DL_QUEUE_CAP; g_dl_cnt--;
        pthread_mutex_unlock(&g_dl_mu);
        run_dl_job(&job);
    }
}

void wa_download_media_async(const char *msg_id, const wa_media_desc_t *desc) {
    uint8_t adl = 1; if (kv_get("cfg:autodl", &adl, 1, NULL) == 0 && !adl) return;
    if (!msg_id || !msg_id[0] || !desc || !desc->has_key || !desc->direct_path[0]) return;
    pthread_mutex_lock(&g_dl_mu);
    if (g_dl_cnt < DL_QUEUE_CAP) {
        media_dl_job_t *j = &g_dl_q[(g_dl_head + g_dl_cnt++) % DL_QUEUE_CAP];
        snprintf(j->msg_id, sizeof(j->msg_id), "%s", msg_id); j->desc = *desc;
        if (g_dl_active < MAX_MEDIA_DL) {
            pthread_t th;
            if (pthread_create(&th, NULL, media_dl_worker, NULL) == 0) { g_dl_active++; pthread_detach(th); }
        }
    }
    pthread_mutex_unlock(&g_dl_mu);
}
