#include "ui/internal.h"
#include <math.h>

static void rrect(cairo_t *cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -1.5708, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, 1.5708);
    cairo_arc(cr, x + r, y + h - r, r, 1.5708, 3.1416);
    cairo_arc(cr, x + r, y + r, r, 3.1416, 4.7124);
    cairo_close_path(cr);
}

static void draw_bubble(cairo_t *cr, double x, double y, double w, double h, int left) {
    rrect(cr, x, y, w, h, 4);
    cairo_set_source_rgb(cr, 0.22, 0.80, 0.58); cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.25, 0.34, 0.38); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
    cairo_move_to(cr, left ? x : x + w, y + h - 4);
    cairo_line_to(cr, left ? x - 6 : x + w + 6, y + h);
    cairo_line_to(cr, left ? x + 5 : x + w - 5, y + h); cairo_close_path(cr);
    cairo_set_source_rgb(cr, 0.22, 0.80, 0.58); cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.25, 0.34, 0.38); cairo_stroke(cr);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.65); cairo_set_line_width(cr, 1.2);
    cairo_move_to(cr, x + 6, y + 6); cairo_line_to(cr, x + w - 6, y + 6);
    cairo_move_to(cr, x + 6, y + 11); cairo_line_to(cr, x + w - 12, y + 11); cairo_stroke(cr);
}

static void on_draw_hero(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer d) {
    (void)a; (void)d; int lt = ui_is_light_mode();
    cairo_translate(cr, (w - 280) / 2.0, (h - 156) / 2.0);
    /* Soft mint organic backdrop */
    cairo_set_source_rgba(cr, 0.22, 0.82, 0.65, lt ? 0.16 : 0.12);
    cairo_save(cr); cairo_translate(cr, 145, 86); cairo_scale(cr, 1.65, 0.82);
    cairo_arc(cr, 0, 0, 74, 0, 6.2832); cairo_fill(cr); cairo_restore(cr);
    /* Laptop (tilted -5 deg) */
    cairo_save(cr); cairo_translate(cr, 178, 76); cairo_rotate(cr, -0.09);
    rrect(cr, -68, -46, 136, 86, 6);
    if (lt) cairo_set_source_rgb(cr, 1, 1, 1); else cairo_set_source_rgb(cr, 0.14, 0.16, 0.16);
    cairo_fill_preserve(cr); cairo_set_source_rgb(cr, 0.33, 0.42, 0.46); cairo_set_line_width(cr, 1.3); cairo_stroke(cr);
    rrect(cr, -62, -40, 124, 74, 3);
    if (lt) cairo_set_source_rgb(cr, 0.93, 0.99, 0.97); else cairo_set_source_rgb(cr, 0.10, 0.14, 0.13);
    cairo_fill_preserve(cr); cairo_set_source_rgba(cr, 0.33, 0.42, 0.46, 0.45); cairo_set_line_width(cr, 1.0); cairo_stroke(cr);
    /* WA logo inside laptop screen */
    cairo_set_source_rgba(cr, 0.55, 0.65, 0.65, 0.55); cairo_set_line_width(cr, 2.0);
    cairo_arc(cr, 0, -4, 11, 0.4, 5.9); cairo_stroke(cr);
    cairo_arc(cr, 0, -4, 4.5, 0.7, 2.6); cairo_stroke(cr);
    /* Laptop base + mint underside */
    rrect(cr, -78, 40, 156, 7, 2);
    if (lt) cairo_set_source_rgb(cr, 0.96, 0.98, 0.98); else cairo_set_source_rgb(cr, 0.18, 0.20, 0.20);
    cairo_fill_preserve(cr); cairo_set_source_rgb(cr, 0.33, 0.42, 0.46); cairo_set_line_width(cr, 1.2); cairo_stroke(cr);
    rrect(cr, -74, 47, 148, 5, 2);
    cairo_set_source_rgb(cr, 0.18, 0.78, 0.58); cairo_fill(cr);
    cairo_restore(cr);
    /* Smartphone (tilted +9 deg) */
    cairo_save(cr); cairo_translate(cr, 56, 98); cairo_rotate(cr, 0.16);
    rrect(cr, -17, -30, 34, 60, 5);
    if (lt) cairo_set_source_rgb(cr, 1, 1, 1); else cairo_set_source_rgb(cr, 0.14, 0.16, 0.16);
    cairo_fill_preserve(cr); cairo_set_source_rgb(cr, 0.33, 0.42, 0.46); cairo_set_line_width(cr, 1.3); cairo_stroke(cr);
    rrect(cr, -13, -23, 26, 46, 2);
    if (lt) cairo_set_source_rgb(cr, 0.93, 0.99, 0.97); else cairo_set_source_rgb(cr, 0.10, 0.14, 0.13);
    cairo_fill_preserve(cr); cairo_set_source_rgba(cr, 0.33, 0.42, 0.46, 0.45); cairo_set_line_width(cr, 1.0); cairo_stroke(cr);
    rrect(cr, -15, 28, 30, 3, 1.5); cairo_set_source_rgb(cr, 0.18, 0.78, 0.58); cairo_fill(cr);
    cairo_restore(cr);
    /* Floating chat bubbles */
    draw_bubble(cr, 96, 52, 36, 18, 1);
    draw_bubble(cr, 70, 96, 34, 17, 0);
}

GtkWidget *ui_build_loading_view(void) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(root, "load-bg"); gtk_widget_set_hexpand(root, TRUE); gtk_widget_set_vexpand(root, TRUE);
    GtkWidget *sp1 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_widget_set_vexpand(sp1, TRUE); gtk_box_append(GTK_BOX(root), sp1);
    GtkWidget *mid = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10); gtk_widget_set_halign(mid, GTK_ALIGN_CENTER);
    GtkWidget *da = gtk_drawing_area_new(); gtk_widget_set_size_request(da, 290, 160);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(da), on_draw_hero, NULL, NULL);
    GtkWidget *pb = gtk_progress_bar_new(); gtk_widget_add_css_class(pb, "sync-pb");
    gtk_widget_set_size_request(pb, 360, 3); gtk_widget_set_margin_top(pb, 14); gtk_widget_set_margin_bottom(pb, 10);
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(pb), 0.15);
    GtkWidget *lbl = gtk_label_new("Loading your chats"); gtk_widget_add_css_class(lbl, "load-title");
    g_ui.lbl_sync = GTK_LABEL(lbl); g_ui.sync_pb = GTK_PROGRESS_BAR(pb);
    GtkWidget *enc = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5); gtk_widget_set_halign(enc, GTK_ALIGN_CENTER);
    GtkWidget *li = gtk_image_new_from_icon_name("changes-prevent-symbolic"); gtk_image_set_pixel_size(GTK_IMAGE(li), 12); gtk_widget_set_opacity(li, 0.65);
    GtkWidget *lt = gtk_label_new("End-to-end encrypted"); gtk_widget_add_css_class(lt, "chat-sub");
    gtk_box_append(GTK_BOX(enc), li); gtk_box_append(GTK_BOX(enc), lt);
    gtk_box_append(GTK_BOX(mid), da); gtk_box_append(GTK_BOX(mid), pb);
    gtk_box_append(GTK_BOX(mid), lbl); gtk_box_append(GTK_BOX(mid), enc);
    gtk_box_append(GTK_BOX(root), mid);
    GtkWidget *sp2 = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0); gtk_widget_set_vexpand(sp2, TRUE); gtk_box_append(GTK_BOX(root), sp2);
    GtkWidget *out = gtk_button_new_with_label("Log out");
    gtk_widget_add_css_class(out, "load-out-btn"); gtk_widget_set_halign(out, GTK_ALIGN_CENTER); gtk_widget_set_margin_bottom(out, 42);
    g_signal_connect(out, "clicked", G_CALLBACK(ui_on_reset_session), NULL);
    gtk_box_append(GTK_BOX(root), out); g_ui.sync_bar = root;
    return root;
}
