#include "ui/internal.h"

gboolean ui_scroll_chat_bottom(gpointer data) {
    (void)data;
    if (!g_ui.sw_chat) return G_SOURCE_REMOVE;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(g_ui.sw_chat);
    gtk_adjustment_set_value(adj, gtk_adjustment_get_upper(adj));
    return G_SOURCE_REMOVE;
}

static void on_vadj_changed(GtkAdjustment *adj, gpointer d) {
    GtkWidget *btn = d;
    double rem = gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj) - gtk_adjustment_get_value(adj);
    gtk_widget_set_visible(btn, rem > 80.0);
}

static void on_scroll_down_clicked(GtkButton *b, gpointer d) {
    (void)b;
    GtkAdjustment *adj = d;
    gtk_adjustment_set_value(adj, gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj));
}

void ui_attach_scroll_fab(GtkWidget *ov, GtkScrolledWindow *sw) {
    GtkWidget *btn = gtk_button_new_from_icon_name("go-down-symbolic");
    gtk_widget_add_css_class(btn, "scroll-down-btn");
    gtk_widget_set_tooltip_text(btn, "Ke pesan terbaru");
    gtk_widget_set_halign(btn, GTK_ALIGN_END);
    gtk_widget_set_valign(btn, GTK_ALIGN_END);
    gtk_widget_set_visible(btn, FALSE);
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(sw);
    g_signal_connect(btn, "clicked", G_CALLBACK(on_scroll_down_clicked), adj);
    g_signal_connect_object(adj, "value-changed", G_CALLBACK(on_vadj_changed), btn, 0);
    g_signal_connect_object(adj, "changed", G_CALLBACK(on_vadj_changed), btn, 0);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), btn);
}
