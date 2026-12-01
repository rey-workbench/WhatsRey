#include "ui/internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct { GtkWidget *win; GtkEntry *caption; char path[512]; } preview_ctx_t;

static int is_image_ext(const char *ext) {
    return !strcmp(ext, "PNG") || !strcmp(ext, "JPG") || !strcmp(ext, "JPEG") ||
           !strcmp(ext, "WEBP") || !strcmp(ext, "GIF");
}

static void on_prev_close(GtkButton *b, gpointer d) { (void)b; gtk_window_destroy(GTK_WINDOW(((preview_ctx_t *)d)->win)); }

static void on_prev_send(GtkButton *b, gpointer d) {
    (void)b;
    preview_ctx_t *ctx = d;
    const char *cap = gtk_editable_get_text(GTK_EDITABLE(ctx->caption));
    if (g_ui.active_jid[0] && g_ui.media_cb)
        g_ui.media_cb(g_ui.active_jid, ctx->path, 0, (cap && cap[0]) ? cap : NULL);
    gtk_window_destroy(GTK_WINDOW(ctx->win));
}

void ui_show_media_preview(GtkWindow *parent, const char *filepath) {
    if (!filepath || !filepath[0]) return;
    const char *base = strrchr(filepath, '/'); base = base ? base + 1 : filepath;
    const char *dot = strrchr(base, '.');
    char ext[16] = "FILE", meta[64];
    if (dot && dot[1]) {
        size_t i = 0;
        for (; dot[i + 1] && i < 12; ++i) ext[i] = (char)toupper((unsigned char)dot[i + 1]);
        ext[i] = '\0';
    }
    struct stat st = {0};
    stat(filepath, &st);
    if (st.st_size >= 1024 * 1024) snprintf(meta, sizeof(meta), "%.1f MB - %s", (double)st.st_size / (1024.0 * 1024.0), ext);
    else snprintf(meta, sizeof(meta), "%ld kB - %s", (long)((st.st_size + 1023) / 1024), ext);

    preview_ctx_t *ctx = calloc(1, sizeof(*ctx));
    if (!ctx) return;
    snprintf(ctx->path, sizeof(ctx->path), "%s", filepath);

    GtkWidget *win = gtk_window_new();
    gtk_window_set_transient_for(GTK_WINDOW(win), parent);
    gtk_window_set_modal(GTK_WINDOW(win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(win), 620, 440);
    gtk_window_set_title(GTK_WINDOW(win), base);
    gtk_widget_add_css_class(win, "wa-preview-win");
    ctx->win = win;
    g_object_set_data_full(G_OBJECT(win), "pctx", ctx, free);

    GtkWidget *vb = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(vb, 12); gtk_widget_set_margin_bottom(vb, 14);
    gtk_widget_set_margin_start(vb, 16); gtk_widget_set_margin_end(vb, 16);

    GtkWidget *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *bx = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_add_css_class(bx, "icon-btn");
    g_signal_connect(bx, "clicked", G_CALLBACK(on_prev_close), ctx);
    GtkWidget *lt = gtk_label_new(base);
    gtk_widget_set_hexpand(lt, TRUE); gtk_widget_add_css_class(lt, "chat-title");
    gtk_box_append(GTK_BOX(top), bx); gtk_box_append(GTK_BOX(top), lt);
    gtk_box_append(GTK_BOX(vb), top);

    GtkWidget *mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_set_vexpand(mid, TRUE); gtk_widget_set_valign(mid, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(mid, GTK_ALIGN_CENTER);
    if (is_image_ext(ext)) {
        GtkWidget *pic = gtk_picture_new_for_filename(filepath);
        gtk_widget_set_size_request(pic, 360, 220);
        gtk_widget_add_css_class(pic, "bubble-img"); gtk_widget_set_overflow(pic, GTK_OVERFLOW_HIDDEN);
        gtk_box_append(GTK_BOX(mid), pic);
    } else {
        gtk_widget_add_css_class(mid, "preview-card");
        GtkWidget *ico = gtk_image_new_from_icon_name("text-x-generic-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(ico), 56);
        GtkWidget *l1 = gtk_label_new("Pratinjau tidak tersedia"), *l2 = gtk_label_new(meta);
        gtk_widget_add_css_class(l1, "chat-title"); gtk_widget_add_css_class(l2, "chat-sub");
        gtk_box_append(GTK_BOX(mid), ico); gtk_box_append(GTK_BOX(mid), l1); gtk_box_append(GTK_BOX(mid), l2);
    }
    gtk_box_append(GTK_BOX(vb), mid);

    GtkWidget *bot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *cap = gtk_entry_new();
    gtk_widget_add_css_class(cap, "wa-search"); gtk_widget_set_hexpand(cap, TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(cap), "Tambah keterangan");
    ctx->caption = GTK_ENTRY(cap);
    GtkWidget *bs = gtk_button_new_from_icon_name("mail-send-symbolic");
    gtk_widget_add_css_class(bs, "send-btn-lg");
    g_signal_connect(bs, "clicked", G_CALLBACK(on_prev_send), ctx);
    g_signal_connect(cap, "activate", G_CALLBACK(on_prev_send), ctx);
    gtk_box_append(GTK_BOX(bot), cap); gtk_box_append(GTK_BOX(bot), bs);
    gtk_box_append(GTK_BOX(vb), bot);
    gtk_window_set_child(GTK_WINDOW(win), vb);
    gtk_window_present(GTK_WINDOW(win));
}
