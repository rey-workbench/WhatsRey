#include "wa_internal.h"

#include "store/store.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char host[128], url_path[512], jid[128]; } pp_dl_t;

static void *pp_download_worker(void *arg) {
    pp_dl_t *dl = arg;
    uint8_t *img = NULL;
    size_t ilen = 0;
    if (tls_http_get(dl->host, 443, dl->url_path, &img, &ilen) == 0 && ilen > 0) {
        char path[576], tmp[592];
        store_jid_path("pp_", dl->jid, ".jpg", path, sizeof(path));
        snprintf(tmp, sizeof(tmp), "%s.tmp", path);
        FILE *f = fopen(tmp, "wb");
        if (f) {
            int ok = fwrite(img, 1, ilen, f) == ilen;
            fclose(f);
            if (ok) rename(tmp, path);
            else remove(tmp);
        }
        wa_emit_refresh();
    }
    free(img); free(dl);
    return NULL;
}

void wa_handle_pp_result(const wa_node_t *node, const char *target_jid) {
    const char *url = wa_node_get_attr(wa_node_find_child(node, "picture"), "url");
    if (!url || strncmp(url, "https://", 8) != 0 || !target_jid || !target_jid[0]) return;
    const char *host_start = url + 8, *slash = strchr(host_start, '/');
    if (!slash || (size_t)(slash - host_start) >= 128) return;
    pp_dl_t *dl = calloc(1, sizeof(*dl));
    if (!dl) return;
    memcpy(dl->host, host_start, (size_t)(slash - host_start));
    snprintf(dl->url_path, sizeof(dl->url_path), "%s", slash);
    snprintf(dl->jid, sizeof(dl->jid), "%s", target_jid);
    pthread_t th;
    if (pthread_create(&th, NULL, pp_download_worker, dl) == 0) pthread_detach(th);
    else free(dl);
}
