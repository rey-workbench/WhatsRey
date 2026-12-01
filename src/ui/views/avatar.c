#include "ui/internal.h"
#include "wa/wa.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define AVATAR_CACHE_CAP 256
#define THUMB_CACHE_CAP  128
typedef struct { char path[256]; time_t mtime; GdkTexture *tex; } avatar_slot_t;
static avatar_slot_t g_av_cache[AVATAR_CACHE_CAP] = {0}, g_th_cache[THUMB_CACHE_CAP] = {0};
static size_t g_av_next = 0, g_th_next = 0;

static GdkTexture *load_scaled_tex(const char *path, int mw, int mh) {
    GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, mw, mh, TRUE, NULL);
    if (!pb) return NULL;
    int w = gdk_pixbuf_get_width(pb), h = gdk_pixbuf_get_height(pb);
    int stride = gdk_pixbuf_get_rowstride(pb), alpha = gdk_pixbuf_get_has_alpha(pb);
    GBytes *bytes = g_bytes_new(gdk_pixbuf_get_pixels(pb), (gsize)(stride * h));
    GdkTexture *tex = gdk_memory_texture_new(w, h, alpha ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8, bytes, (gsize)stride);
    g_bytes_unref(bytes);
    g_object_unref(pb);
    return tex;
}

static GdkTexture *load_cached_tex(avatar_slot_t *cache, size_t cap, size_t *next,
                                   const char *path, int mw, int mh) {
    if (!path || !path[0]) return NULL;
    struct stat st;
    if (stat(path, &st) != 0) return NULL;
    for (size_t i = 0; i < cap; ++i) {
        if (cache[i].tex && strcmp(cache[i].path, path) == 0) {
            if (cache[i].mtime == st.st_mtime) return cache[i].tex;
            g_clear_object(&cache[i].tex);
            cache[i].tex = load_scaled_tex(path, mw, mh);
            cache[i].mtime = st.st_mtime;
            return cache[i].tex;
        }
    }
    GdkTexture *t = load_scaled_tex(path, mw, mh);
    if (!t) return NULL;
    avatar_slot_t *s = &cache[(*next)++ % cap];
    g_clear_object(&s->tex);
    snprintf(s->path, sizeof(s->path), "%.255s", path);
    s->mtime = st.st_mtime; s->tex = t;
    return t;
}

GdkTexture *ui_peek_thumb_tex(const char *path) {
    for (size_t i = 0; path && path[0] && i < THUMB_CACHE_CAP; ++i)
        if (g_th_cache[i].tex && strcmp(g_th_cache[i].path, path) == 0) return g_th_cache[i].tex;
    return NULL;
}
GdkTexture *ui_load_thumb_tex(const char *path, int max_w, int max_h) {
    return load_cached_tex(g_th_cache, THUMB_CACHE_CAP, &g_th_next, path, max_w, max_h);
}

void ui_format_jid(const char *jid, char *out, size_t cap) {
    const char *rj = (jid && strstr(jid, "@lid")) ? hist_resolve_jid(jid) : jid;
    if (!rj || !rj[0]) { snprintf(out, cap, "%s", ""); return; }
    if (strstr(rj, "@lid")) {
        char nm[64];
        if (store_get_contact_name(rj, nm, sizeof(nm)) == 0) snprintf(out, cap, "%s", nm);
        else snprintf(out, cap, "Pengguna");
        return;
    }
    char tmp[128]; snprintf(tmp, sizeof(tmp), "%s", rj);
    int is_pn = (!strchr(rj, '@') || strstr(rj, "@s.whatsapp.net") != NULL);
    char *at = strchr(tmp, '@'); if (at) *at = '\0';
    char *col = strchr(tmp, ':'); if (col) *col = '\0';
    size_t n = strlen(tmp);
    int dig = (n >= 7 && n <= 15);
    for (size_t i = 0; i < n && dig; ++i) if (tmp[i] < '0' || tmp[i] > '9') dig = 0;
    if (is_pn && dig && n >= 10 && n <= 14 && tmp[0] == '6' && tmp[1] == '2')
        snprintf(out, cap, "+62 %.3s-%.4s-%s", tmp + 2, tmp + 5, tmp + 9);
    else if (is_pn && dig && n <= 13)
        snprintf(out, cap, "+%s", tmp);
    else if (is_pn && dig)
        snprintf(out, cap, "Pengguna");
    else
        snprintf(out, cap, "%s", tmp);
}

GtkWidget *ui_make_avatar(const char *pp_path, int size) {
    GtkWidget *slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(slot, size, size);
    gtk_widget_set_hexpand(slot, FALSE); gtk_widget_set_vexpand(slot, FALSE);
    gtk_widget_set_halign(slot, GTK_ALIGN_START); gtk_widget_set_valign(slot, GTK_ALIGN_CENTER);
    gtk_widget_set_overflow(slot, GTK_OVERFLOW_HIDDEN);
    GdkTexture *tex = load_cached_tex(g_av_cache, AVATAR_CACHE_CAP, &g_av_next, pp_path, 48, 48);
    GtkWidget *img = tex ? gtk_image_new_from_paintable(GDK_PAINTABLE(tex))
                         : gtk_image_new_from_icon_name("avatar-default-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(img), tex ? size : size / 2);
    gtk_widget_set_size_request(img, size, size);
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER); gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(slot, tex ? "avatar" : "avatar-default");
    gtk_box_append(GTK_BOX(slot), img);
    return slot;
}
