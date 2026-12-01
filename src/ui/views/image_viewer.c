#include "ui/internal.h"
#include <stdlib.h>

typedef struct {
    GtkWidget *win, *pic, *bfs;
    int nat_w, nat_h, fs;
    double zoom;
} img_view_t;

static void apply_zoom(img_view_t *v) {
    if (v->zoom <= 0.0 || v->nat_w <= 0 || v->nat_h <= 0) {
        gtk_widget_set_size_request(v->pic, -1, -1);
        gtk_widget_set_halign(v->pic, GTK_ALIGN_FILL);
        gtk_widget_set_valign(v->pic, GTK_ALIGN_FILL);
        gtk_picture_set_can_shrink(GTK_PICTURE(v->pic), TRUE);
        return;
    }
    int w = (int)(v->nat_w * v->zoom), h = (int)(v->nat_h * v->zoom);
    if (w < 64) w = 64; else if (w > 4096) w = 4096;
    if (h < 64) h = 64; else if (h > 4096) h = 4096;
    gtk_picture_set_can_shrink(GTK_PICTURE(v->pic), FALSE);
    gtk_widget_set_halign(v->pic, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(v->pic, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(v->pic, w, h);
}

static void on_zin(GtkButton *b, gpointer d) {
    (void)b; img_view_t *v = d; v->zoom = (v->zoom <= 0.0) ? 1.25 : v->zoom * 1.25;
    if (v->zoom > 4.0) v->zoom = 4.0;
    apply_zoom(v);
}
static void on_zout(GtkButton *b, gpointer d) {
    (void)b; img_view_t *v = d; v->zoom = (v->zoom <= 0.0) ? 0.75 : v->zoom / 1.25;
    if (v->zoom < 0.25) v->zoom = 0.25;
    apply_zoom(v);
}
static void on_zfit(GtkButton *b, gpointer d) { (void)b; img_view_t *v = d; v->zoom = 0.0; apply_zoom(v); }
static void on_close(GtkButton *b, gpointer d) { (void)b; gtk_window_destroy(GTK_WINDOW(((img_view_t *)d)->win)); }
static void on_fs(GtkButton *b, gpointer d) {
    (void)b; img_view_t *v = d; v->fs = !v->fs;
    if (v->fs) gtk_window_fullscreen(GTK_WINDOW(v->win)); else gtk_window_unfullscreen(GTK_WINDOW(v->win));
    gtk_button_set_icon_name(GTK_BUTTON(v->bfs), v->fs ? "view-restore-symbolic" : "view-fullscreen-symbolic");
}
static gboolean on_key(GtkEventControllerKey *c, guint key, guint kc, GdkModifierType m, gpointer d) {
    (void)c; (void)kc; (void)m; img_view_t *v = d;
    if (key == GDK_KEY_Escape) { gtk_window_destroy(GTK_WINDOW(v->win)); return TRUE; }
    if (key == GDK_KEY_plus || key == GDK_KEY_equal) { on_zin(NULL, v); return TRUE; }
    if (key == GDK_KEY_minus) { on_zout(NULL, v); return TRUE; }
    if (key == GDK_KEY_0) { on_zfit(NULL, v); return TRUE; }
    if (key == GDK_KEY_f || key == GDK_KEY_F) { on_fs(NULL, v); return TRUE; }
    return FALSE;
}
static GtkWidget *mk_btn(const char *ico, const char *tip, GCallback cb, gpointer d) {
    GtkWidget *b = gtk_button_new_from_icon_name(ico);
    gtk_widget_add_css_class(b, "icon-btn"); gtk_widget_set_tooltip_text(b, tip);
    g_signal_connect(b, "clicked", cb, d);
    return b;
}
void ui_show_image_viewer(GtkWindow *parent, const char *path) {
    if (!path || !path[0]) return;
    img_view_t *v = calloc(1, sizeof(*v)); if (!v) return;
    v->fs = 1; v->win = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(v->win), "Preview");
    gtk_window_set_default_size(GTK_WINDOW(v->win), 960, 640);
    gtk_window_fullscreen(GTK_WINDOW(v->win));
    if (parent) gtk_window_set_transient_for(GTK_WINDOW(v->win), parent);
    gtk_window_set_modal(GTK_WINDOW(v->win), TRUE);
    gtk_widget_add_css_class(v->win, "wa-preview-win");
    g_object_set_data_full(G_OBJECT(v->win), "ivctx", v, free);
    GdkTexture *tex = gdk_texture_new_from_filename(path, NULL);
    if (tex) { v->nat_w = gdk_texture_get_width(tex); v->nat_h = gdk_texture_get_height(tex); }
    v->pic = tex ? gtk_picture_new_for_paintable(GDK_PAINTABLE(tex)) : gtk_picture_new_for_filename(path);
    if (tex) g_object_unref(tex);
    gtk_picture_set_content_fit(GTK_PICTURE(v->pic), GTK_CONTENT_FIT_CONTAIN);
    gtk_widget_set_hexpand(v->pic, TRUE); gtk_widget_set_vexpand(v->pic, TRUE);
    GtkWidget *sw = gtk_scrolled_window_new(), *ov = gtk_overlay_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), v->pic);
    gtk_overlay_set_child(GTK_OVERLAY(ov), sw);
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_add_css_class(bar, "vid-bar");
    gtk_widget_set_halign(bar, GTK_ALIGN_CENTER); gtk_widget_set_valign(bar, GTK_ALIGN_END);
    v->bfs = mk_btn("view-restore-symbolic", "Fullscreen (F)", G_CALLBACK(on_fs), v);
    gtk_box_append(GTK_BOX(bar), mk_btn("zoom-out-symbolic", "Perkecil (-)", G_CALLBACK(on_zout), v));
    gtk_box_append(GTK_BOX(bar), mk_btn("zoom-original-symbolic", "Sesuai layar (0)", G_CALLBACK(on_zfit), v));
    gtk_box_append(GTK_BOX(bar), mk_btn("zoom-in-symbolic", "Perbesar (+)", G_CALLBACK(on_zin), v));
    gtk_box_append(GTK_BOX(bar), v->bfs);
    gtk_box_append(GTK_BOX(bar), mk_btn("window-close-symbolic", "Tutup (Esc)", G_CALLBACK(on_close), v));
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), bar);
    GtkEventController *kc = gtk_event_controller_key_new();
    g_signal_connect(kc, "key-pressed", G_CALLBACK(on_key), v);
    gtk_widget_add_controller(v->win, kc);
    gtk_window_set_child(GTK_WINDOW(v->win), ov);
    gtk_window_present(GTK_WINDOW(v->win));
}
