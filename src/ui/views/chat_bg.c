#include "ui/internal.h"
#include "store/store.h"

#include <math.h>

static void draw_tile(cairo_t *cr, double ox, double oy) {
    /* Chat bubble */
    cairo_new_sub_path(cr);
    cairo_arc(cr, ox + 22, oy + 22, 10, 0, 2 * 3.14159265);
    cairo_move_to(cr, ox + 15, oy + 30); cairo_line_to(cr, ox + 10, oy + 35);
    /* Paper plane */
    cairo_move_to(cr, ox + 64, oy + 16); cairo_line_to(cr, ox + 82, oy + 22);
    cairo_line_to(cr, ox + 68, oy + 30); cairo_close_path(cr);
    /* Star / sparkle */
    cairo_move_to(cr, ox + 114, oy + 18); cairo_line_to(cr, ox + 114, oy + 32);
    cairo_move_to(cr, ox + 107, oy + 25); cairo_line_to(cr, ox + 121, oy + 25);
    /* Smile face */
    cairo_new_sub_path(cr);
    cairo_arc(cr, ox + 42, oy + 72, 11, 0, 2 * 3.14159265);
    cairo_new_sub_path(cr);
    cairo_arc(cr, ox + 42, oy + 73, 5.5, 0.25, 2.89);
    /* Music note */
    cairo_move_to(cr, ox + 96, oy + 82); cairo_line_to(cr, ox + 96, oy + 62);
    cairo_line_to(cr, ox + 110, oy + 58); cairo_line_to(cr, ox + 110, oy + 76);
    cairo_new_sub_path(cr); cairo_arc(cr, ox + 92, oy + 82, 4, 0, 2 * 3.14159265);
    cairo_new_sub_path(cr); cairo_arc(cr, ox + 106, oy + 76, 4, 0, 2 * 3.14159265);
    /* Phone handset / arc */
    cairo_new_sub_path(cr);
    cairo_arc(cr, ox + 24, oy + 118, 9, 0.6, 2.5);
    /* Small diamond */
    cairo_move_to(cr, ox + 78, oy + 106); cairo_line_to(cr, ox + 86, oy + 114);
    cairo_line_to(cr, ox + 78, oy + 122); cairo_line_to(cr, ox + 70, oy + 114);
    cairo_close_path(cr);
    /* Envelope */
    cairo_rectangle(cr, ox + 112, oy + 108, 18, 12);
    cairo_move_to(cr, ox + 112, oy + 108); cairo_line_to(cr, ox + 121, oy + 115);
    cairo_line_to(cr, ox + 130, oy + 108);
}

static GtkWidget *g_chat_bg_da = NULL;
void ui_redraw_chat_bg(void) { if (g_chat_bg_da) gtk_widget_queue_draw(g_chat_bg_da); }

static void on_draw_chat_bg(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data) {
    (void)area; (void)data;
    int lt = ui_is_light_mode();
    if (lt) cairo_set_source_rgb(cr, 0.937, 0.918, 0.886);
    else cairo_set_source_rgb(cr, 0.067, 0.071, 0.071);
    cairo_paint(cr);
    if (lt) cairo_set_source_rgba(cr, 0.45, 0.40, 0.35, 0.075);
    else cairo_set_source_rgba(cr, 0.90, 0.92, 0.92, 0.045);
    cairo_set_line_width(cr, 1.35);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    for (int y = 0; y < h + 140; y += 140)
        for (int x = 0; x < w + 140; x += 140)
            draw_tile(cr, (double)x + ((y / 140) % 2 ? 70.0 : 0.0), (double)y);
    cairo_stroke(cr);
}

GtkWidget *ui_build_chat_bg(void) {
    GtkWidget *bg = gtk_drawing_area_new(); g_chat_bg_da = bg;
    gtk_widget_set_hexpand(bg, TRUE);
    gtk_widget_set_vexpand(bg, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(bg), on_draw_chat_bg, NULL, NULL);
    return bg;
}

static void on_draw_tick(GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer data) {
    (void)w; (void)h; (void)data;
    int st = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(a), "tick_st"));
    if (st >= WA_STATUS_READ) cairo_set_source_rgb(cr, 0.325, 0.741, 0.922); /* #53bdeb */
    else cairo_set_source_rgba(cr, 0.682, 0.729, 0.757, 0.85); /* #aebac1 */
    cairo_set_line_width(cr, 1.5);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    if (st == WA_STATUS_PENDING) {
        cairo_arc(cr, 8, 6, 4.2, 0, 2 * 3.14159265);
        cairo_move_to(cr, 8, 3.6); cairo_line_to(cr, 8, 6.2); cairo_line_to(cr, 10, 7.2);
    } else if (st >= WA_STATUS_DELIVERY_ACK) {
        cairo_move_to(cr, 1.5, 6.2); cairo_line_to(cr, 4.8, 9.4); cairo_line_to(cr, 10.6, 2.4);
        cairo_move_to(cr, 7.6, 7.8); cairo_line_to(cr, 8.9, 9.4); cairo_line_to(cr, 14.7, 2.4);
    } else {
        cairo_move_to(cr, 3.5, 6.2); cairo_line_to(cr, 6.8, 9.4); cairo_line_to(cr, 12.6, 2.4);
    }
    cairo_stroke(cr);
}

GtkWidget *ui_make_tick_widget(int status) {
    GtkWidget *da = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(da), 16);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(da), 11);
    gtk_widget_set_valign(da, GTK_ALIGN_END);
    gtk_widget_set_margin_bottom(da, 2);
    g_object_set_data(G_OBJECT(da), "tick_st", GINT_TO_POINTER(status));
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(da), on_draw_tick, NULL, NULL);
    return da;
}
