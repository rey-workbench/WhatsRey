#include "ui/internal.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define AVATAR_CACHE_CAP 256

typedef struct {
    char path[256];
    time_t mtime;
    GdkTexture *tex;
} avatar_slot_t;

static avatar_slot_t g_av_cache[AVATAR_CACHE_CAP] = {0};
static size_t g_av_next = 0;

static GdkTexture *load_scaled_48(const char *path) {
    GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, 48, 48, TRUE, NULL);
    if (!pb) return NULL;
    int w = gdk_pixbuf_get_width(pb), h = gdk_pixbuf_get_height(pb);
    int stride = gdk_pixbuf_get_rowstride(pb), alpha = gdk_pixbuf_get_has_alpha(pb);
    GBytes *bytes = g_bytes_new(gdk_pixbuf_get_pixels(pb), (gsize)(stride * h));
    GdkTexture *tex = gdk_memory_texture_new(w, h, alpha ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8, bytes, (gsize)stride);
    g_bytes_unref(bytes);
    g_object_unref(pb);
    return tex;
}

static GdkTexture *load_cached_avatar(const char *pp_path) {
    if (!pp_path || !pp_path[0]) return NULL;
    struct stat st;
    if (stat(pp_path, &st) != 0) return NULL;
    for (size_t i = 0; i < AVATAR_CACHE_CAP; ++i) {
        if (g_av_cache[i].tex && strcmp(g_av_cache[i].path, pp_path) == 0) {
            if (g_av_cache[i].mtime == st.st_mtime) return g_av_cache[i].tex;
            g_clear_object(&g_av_cache[i].tex);
            g_av_cache[i].tex = load_scaled_48(pp_path);
            g_av_cache[i].mtime = st.st_mtime;
            return g_av_cache[i].tex;
        }
    }
    GdkTexture *t = load_scaled_48(pp_path);
    if (!t) return NULL;
    avatar_slot_t *s = &g_av_cache[g_av_next++ % AVATAR_CACHE_CAP];
    g_clear_object(&s->tex);
    snprintf(s->path, sizeof(s->path), "%.255s", pp_path);
    s->mtime = st.st_mtime; s->tex = t;
    return t;
}

void ui_format_jid(const char *jid, char *out, size_t cap) {
    snprintf(out, cap, "%s", jid);
    char *at = strchr(out, '@'); if (at) *at = '\0';
    char *col = strchr(out, ':'); if (col) *col = '\0';
}

GtkWidget *ui_make_avatar(const char *pp_path, int size) {
    GtkWidget *slot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_size_request(slot, size, size);
    gtk_widget_set_hexpand(slot, FALSE); gtk_widget_set_vexpand(slot, FALSE);
    gtk_widget_set_halign(slot, GTK_ALIGN_START); gtk_widget_set_valign(slot, GTK_ALIGN_CENTER);
    gtk_widget_set_overflow(slot, GTK_OVERFLOW_HIDDEN);
    GdkTexture *tex = load_cached_avatar(pp_path);
    GtkWidget *img = tex ? gtk_image_new_from_paintable(GDK_PAINTABLE(tex))
                         : gtk_image_new_from_icon_name("avatar-default-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(img), tex ? size : size / 2);
    gtk_widget_set_size_request(img, size, size);
    gtk_widget_set_halign(img, GTK_ALIGN_CENTER); gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(slot, tex ? "avatar" : "avatar-default");
    gtk_box_append(GTK_BOX(slot), img);
    return slot;
}
