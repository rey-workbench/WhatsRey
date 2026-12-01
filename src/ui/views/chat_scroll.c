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

GtkWidget *ui_build_chat_view(void) {
    GtkWidget *ov = gtk_overlay_new(), *sw = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(ov, TRUE); gtk_widget_set_vexpand(ov, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(ov), ui_build_chat_bg());
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_add_css_class(sw, "wa-chat-bg"); gtk_widget_set_hexpand(sw, TRUE); gtk_widget_set_vexpand(sw, TRUE);
    g_ui.sw_chat = GTK_SCROLLED_WINDOW(sw);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(box, TRUE); gtk_widget_set_halign(box, GTK_ALIGN_FILL);
    gtk_widget_set_margin_top(box, 12); gtk_widget_set_margin_bottom(box, 12);
    gtk_widget_set_margin_start(box, 24); gtk_widget_set_margin_end(box, 24);
    g_ui.box_chat = GTK_BOX(box); gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), sw); ui_attach_scroll_fab(ov, GTK_SCROLLED_WINDOW(sw));
    return ov;
}

static guint g_typ_tmr = 0;
static gboolean on_typ_expire(gpointer d) {
    (void)d; g_typ_tmr = 0; ui_render_contacts(); ui_update_chat_header(); return G_SOURCE_REMOVE;
}
const char *ui_contact_preview(const wa_contact_t *c, int *st, int *typ) {
    int ps = WA_PRES_UNKNOWN; int64_t ls = 0; *typ = 0; *st = 0;
    if (store_get_presence(c->jid, &ps, &ls) == 0 && (ps == WA_PRES_COMPOSING || ps == WA_PRES_RECORDING)) {
        if (!g_typ_tmr) g_typ_tmr = g_timeout_add_seconds(16, on_typ_expire, NULL);
        *typ = 1; return ps == WA_PRES_RECORDING ? "merekam audio..." : "mengetik...";
    }
    *st = store_get_last_msg_status(c->jid); return c->last_msg;
}
