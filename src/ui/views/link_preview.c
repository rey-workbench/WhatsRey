#include "ui/internal.h"
#include "net/net.h"
#include "store/store.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char url[256], host[128], path[256]; } og_job_t;

static void *og_worker(void *arg) {
    og_job_t *j = arg; uint8_t *body = NULL; size_t blen = 0;
    char key[280], title[128] = ""; snprintf(key, sizeof(key), "og:%s", j->url);
    if (tls_http_get(j->host, 443, j->path, &body, &blen) == 0 && body && blen > 0) {
        const char *t1 = strstr((char *)body, "<title");
        const char *gt = t1 ? strchr(t1, '>') : NULL;
        const char *t2 = gt ? strstr(gt + 1, "</title>") : NULL;
        if (gt && t2 && t2 > gt + 1) {
            size_t n = (size_t)(t2 - (gt + 1)); if (n >= sizeof(title)) n = sizeof(title) - 1;
            memcpy(title, gt + 1, n); title[n] = '\0';
            for (char *p = title; *p; ++p) if (*p == '\r' || *p == '\n' || *p == '\t') *p = ' ';
        }
        free(body);
    }
    kv_put(key, title[0] ? title : "-", strlen(title[0] ? title : "-") + 1);
    if (title[0]) ui_gtk_refresh_chats();
    free(j); return NULL;
}

GtkWidget *ui_maybe_link_preview(const char *text) {
    if (!text) return NULL;
    const char *u = strstr(text, "https://");
    if (!u) return NULL;
    size_t ulen = 0;
    while (u[ulen] && u[ulen] != ' ' && u[ulen] != '\n' && u[ulen] != '\r' && ulen < 255) ulen++;
    if (ulen < 12) return NULL;
    char url[256], key[280], cached[128] = "";
    memcpy(url, u, ulen); url[ulen] = '\0'; snprintf(key, sizeof(key), "og:%s", url);
    if (kv_get(key, cached, sizeof(cached) - 1, NULL) == 0) {
        if (!cached[0] || strcmp(cached, "-") == 0) return NULL;
        GtkWidget *l = gtk_label_new(cached); gtk_widget_add_css_class(l, "bubble-quote");
        gtk_label_set_xalign(GTK_LABEL(l), 0.0f); gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        return l;
    }
    og_job_t *j = calloc(1, sizeof(*j));
    if (!j) return NULL;
    snprintf(j->url, sizeof(j->url), "%s", url);
    if (sscanf(url, "https://%127[^/]%255s", j->host, j->path) >= 1) {
        if (!j->path[0]) snprintf(j->path, sizeof(j->path), "/");
        kv_put(key, "-", 2);
        pthread_t th; if (pthread_create(&th, NULL, og_worker, j) == 0) { pthread_detach(th); return NULL; }
    }
    free(j); return NULL;
}
